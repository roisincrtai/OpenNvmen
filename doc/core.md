# Core

The core is the bottom layer of the engine: memory, jobs, containers, names, numbers, logging, results, reflection, serialization, files and time. It uses only the C++20 standard library and the system's own calls, and every other module may use it.

It builds as the static library `numen_core` from `src/numen/core`. Headers are included either by name (`#include "jobs.hpp"`) or by their full path (`#include "numen/core/jobs.hpp"`); everything is in the namespace `numen`. The tests are in `tests/core`, one program per area, run by `ctest`.

| Header | What it holds |
|---|---|
| `math.hpp` | vectors, quaternions, matrices, transforms, rays, boxes |
| `memory.hpp` | budgets, budgeted allocation, linear, frame and pool allocators |
| `jobs.hpp` | the worker pool, groups, task graphs, parallel loops, the main-thread queue, services |
| `smallvector.hpp`, `slotmap.hpp`, `ringbuffer.hpp` | containers |
| `name.hpp`, `hash.hpp`, `numeric.hpp` | interned names, 64-bit hashing, half floats and fixed point |
| `log.hpp`, `result.hpp` | logging with levels and sinks; `Result<T>`, `Status` and `Error` |
| `value.hpp`, `json.hpp` | a tree of plain values and the JSON reader and writer |
| `reflect.hpp`, `serialize.hpp` | type descriptions and the binary and JSON formats built on them |
| `files.hpp` | file systems, mapped files, packages, the mount table, loading on the job pool |
| `clock.hpp` | the high-resolution clock, stopwatches and the fixed-step game clock |
| `status.hpp` | the core's state as JSON for the control `status` command |

## Errors

Functions that can fail return `Result<T>` (a value or an `Error`) or `Status` (`Result<void>`). An `Error` has a code (`Errc::NotFound`, `Invalid`, `Io`, `Corrupt`, `Unsupported`, `OutOfMemory`, `OutOfRange`, `Cancelled`, ...) and a message written for people.

```cpp
Result<Blob> blob = files.load("levels/harbour.json");
if (!blob) logError("files", "{}", blob.error().message);
```

Using `value()` on a result that holds an error ends the program with the message; check first.

## Logging

`logger()` is the program's logger; it starts with a console sink. `logInfo(category, format, arguments...)` and its siblings for trace, debug, warning, error and fatal format with `std::format` only when the line will be written.

- Levels: `setLevel(LogLevel::Debug)` for all, `setCategoryLevel("render", LogLevel::Trace)` for one category.
- Sinks: `ConsoleSink`, `FileSink::open(path)`, and `MemorySink` that keeps the newest lines for tests. Each sink has its own minimum level. Sinks are called under one lock, so lines from many threads never interleave.
- `written(level)` counts the lines written at each level; the status report shows warnings and errors.

## Memory

A `MemoryBudget` is a named set of live counters: bytes, peak, live allocations, allocations, frees and failures, with an optional limit. `memoryBudget("render")` returns the budget of that name, made the first time; budgets live as long as the program. A reservation past the limit fails and counts a failure; `reserve` reserves without the check, and `overBudget()` reports the result.

- `budgetAllocate` / `budgetFree`, `BudgetAllocator<T>` for standard containers, and `BudgetResource` for `std::pmr` containers count their memory in a budget.
- `LinearAllocator` hands out memory from one block by moving an offset. It is safe to use from many threads at once, never runs destructors, and is emptied with `reset()` or `rewind(marker)`.
- `FrameAllocator` keeps one linear allocator per frame in flight; `nextFrame()` empties the oldest. Memory from frame N stays valid until frame N + frames in flight.
- `PoolAllocator` hands out blocks of one size from chunks, with an optional block limit and budget. `ObjectPool<T>` builds and destroys objects in one. Both are safe to use from many threads.
- `memoryCounters()` lists every budget; `memoryReport()` writes them as a JSON array.

## Jobs

`JobSystem` is the engine's one worker pool; nothing else starts threads. `JobSystem::engine()` is the shared instance with one worker less than the machine has cores; tests make their own with `JobOptions{workers}`. The thread that makes a job system is its main thread.

```cpp
JobGroup group;
for (auto &mesh : meshes) jobs.submit(group, [&mesh] { mesh.build(); });
jobs.wait(group);
```

- **Submitting.** `submit(task)`, `submit(group, task)` and `async(task)` (which returns a `JobHandle`) take a priority: `High`, `Normal` or `Low`. A `Task` stores captures of up to 48 bytes inline and larger ones on the heap; it may hold move-only captures.
- **Waiting helps.** `wait(group)`, `wait(handle)` and `waitIdle()` run other jobs while they wait, so a job may wait for jobs it started. On the main thread, waiting also runs main-thread tasks. A thread with nothing to do sleeps until work arrives.
- **Exceptions.** An exception thrown by a job is kept by its group and thrown again, once, by `wait`. Exceptions from detached jobs are logged.
- **Task graphs.** `TaskGraph::add(task, priority)` returns an id and `precede(before, after)` adds an edge. `run(graph)` refuses a graph with a cycle; otherwise each task starts when all the tasks before it have finished. After a task throws, the tasks that have not started are skipped.
- **Parallel loops.** `parallelFor(begin, end, grain, body(first, last))` and `parallelForEach(begin, end, body(i))` split a range into chunks; the caller runs the first chunk itself.
- **The main thread.** `runOnMain(task)` queues work for the main thread from any thread; the main loop calls `pumpMain()` once a frame.
- **Services.** `service(name, body(stop_token))` starts a long-running thread owned by the job system for work that blocks, such as sockets. It is asked to stop and joined when the job system ends.
- `stats()` counts jobs run on each thread, jobs stolen and sleeps.

Each participating thread (the main thread and every worker) has a work-stealing deque per priority: it takes its own newest work first and steals the oldest work of others. Threads that are neither use a shared queue. A thread never blocks while there is work it could run, and the job system never misses a wake-up: a sleeping thread is woken by new work, by a finished group, or by main-thread work.

A job that waits for main-thread work must not run on the main thread: if the main thread itself picks up such a job while waiting, it waits for itself.

## Containers and utilities

- `SmallVector<T, N>` holds up to N items inside itself and moves to the heap beyond that; it has the interface of `std::vector`.
- `SlotMap<T>` stores values densely and gives out `Handle<T>`s of a 32-bit index and a 32-bit generation. A handle to an erased value never reaches a value stored later in its place. A slot whose generation runs out is retired. `HandlePool` gives out the same handles without storage.
- `RingBuffer<T>` is a fixed-capacity queue at both ends, with `pushOverwrite` to drop the oldest item. `SpscQueue<T>` passes items from one thread to one other without locks.
- `Name` is an interned string held as a 64-bit hash. Equal texts give equal names; `view()` gives the text back. `"player"_name` makes the same name at compile time. Names are interned once, safely from any thread, and a hash collision is reported.
- `hash64` hashes text (also at compile time) and `hashBytes` hashes memory; `mix64`, `hashCombine` and `fnv1a64` complete the set.
- `Half`, `floatToHalf` and `halfToFloat` convert between 32-bit and 16-bit floats with round-to-nearest-even, keeping infinities, NaNs and subnormals.
- `Fixed<FractionBits, Storage>` is deterministic fixed-point arithmetic on 32-bit (`Fixed16`, 16.16) or 64-bit (`Fixed32`, 32.32) storage. Products and quotients saturate instead of overflowing, and `sqrt` gives the exact root rounded down to the last bit.

## Values and JSON

A `Value` is null, a boolean, a signed or unsigned 64-bit integer, a double, a string, an array or an object whose members keep their order. Serialization, the control socket and tools all exchange values.

`json::parse(text, options)` reads strict JSON (RFC 8259): UTF-8 is checked, `\u` escapes and surrogate pairs are decoded, integers that fit stay integers, and other numbers are read as the nearest double. Errors give the line and column. Comments and trailing commas can be allowed; nesting is limited (256 by default).

`json::write(value, options)` writes compact or indented JSON. Doubles are written with the fewest digits that read back to the same bits and always with a point or exponent, so their kind survives a round trip. Infinities and NaNs are written as null; invalid UTF-8 is replaced.

## Reflection

A type describes its fields once, in a static member function or a specialisation of `numen::Describe<T>`:

```cpp
struct Player {
    std::string name;
    float health = 1;
    std::vector<Item> items;

    static void describe(numen::TypeBuilder<Player> &t) {
        t.name("Player")
            .version(2)
            .field("name", &Player::name)
            .field("health", &Player::health).range(0, 1).alias("hp")
            .field("items", &Player::items);
    }
};
```

`typeOf<T>()` returns the `TypeInfo`: its name, kind, size, alignment, version and fields (name, type, offset, flags, aliases, range, note and free attributes). Builders also offer `base<B>()` to take in a base type's fields, `transient()`, `required()`, `readOnly()`, `hidden()`, `typeAttribute`, `typeAlias` and `upgrade`. Enums list their values with `value("fire", Element::Fire)`, and `flagsEnum()` marks bit flags.

The kinds are bool, the eight integer sizes, float, double, `std::string`, `Name`, enums, described structs, `std::vector<T>` and `std::array<T, N>`. The math types are described by the core. A description is built on first use, once, safely from any thread, and types may hold arrays of themselves. `findType(name)` and `registeredTypes()` give the registered descriptions; `fieldValue` and `setFieldValue` read and write a field by its path (`"stats.strength"`), honouring ranges and read-only fields.

## Serialization

`toValue(object)` turns any described object into a `Value`; `fromValue(object, value, options)` fills an object from one. Both formats are built on these two.

- Fields are matched by name or alias, never by position, so fields can be added, removed, renamed and reordered.
- Enums are written by name, so their numbers can change; flags are written as `"read|write"`.
- Numbers convert where nothing is lost: integers into floats, whole doubles into integers. A value that does not fit is refused and reported. Floats keep `nan`, `inf` and `-inf`.
- A struct whose version is not 1 is written with a `$version` member. Older data is passed through the type's `upgrade(data, fromVersion)` function before it is read; newer data is read as far as it goes and reported.
- A `LoadReport` lists unknown fields, missing fields, problems and upgrades. Loading succeeds unless the data is not an object of the type; with `strict`, any problem or unknown field fails it.

`saveBinary` / `loadBinary` use the binary format: the magic `NUMB`, the format version, the type name and version, the payload size and a 64-bit checksum, then a table of the keys and the tagged value tree with variable-length integers. Damaged, cut or lengthened data is refused, and decoding never allocates more than the data could hold.

`saveJson` / `loadJson` write a document `{"type": ..., "version": ..., "data": ...}` that people can read and edit.

## Files

`FileSystem` is the interface every source of files offers: `stat`, `load` (a `Blob`), `list`, and on writable ones `save` and `remove`. Paths inside a file system use `/`, never leave its root, and are tidied by `normalizePath`.

- A `Blob` is read-only bytes that share their owner: a vector, a mapped file or part of a package.
- `MappedFile` maps a file into memory; `mapFile`, `readFileBytes` and `writeFileBytes` (which replaces a file in one step) work on real paths.
- `FolderFileSystem` serves a folder; files at least `mapThreshold` long are mapped instead of read.
- `PackageWriter` builds a package, the engine's archive: files aligned to 16 bytes, a sorted directory and a checksum for the directory and every file. `PackageFileSystem` opens one by mapping it, and every load is checked against its checksum.
- `MountTable` joins file systems into one tree. Each mount has a point and a priority; a path is served by the highest-priority mount that has it, and at equal priority by the latest. Listings merge all mounts, and mount points show as folders. Saves go to the first writable mount. The table is safe to read while mounts change.
- `AsyncLoader` loads files on the job pool: `load(path, priority, onMainThread)` returns a `LoadRequest` that can be waited on (helping with work) or cancelled while it waits, and calls its callback on the main thread.

## Time

- `Clock::nanoseconds()` reads the steady high-resolution clock; `Stopwatch` measures from a start.
- `GameClock(step, maxSteps)` turns real frame times into fixed simulation steps, counted in whole nanoseconds so no time drifts. `advance(seconds)` returns how many steps to simulate, never more than `maxSteps` (the rest is dropped and counted), and `alpha()` is the fraction of a step left, for interpolation between the last two states. It also scales time, pauses, and runs single steps while paused.

## Status

`coreStatus(&jobs)` writes one JSON object with the memory budgets, the job system's counters, the name table and the counts of warnings and errors logged, ready to be added to the answer of the control `status` command.

## Budgets

`tests/core/budget_tests.cpp` measures the core against stated budgets on every run, taking the best of three rounds. On the first development machine (10 cores, 9 workers) the results were:

| Work | Measured | Budget |
|---|---|---|
| 1,000,000 small jobs submitted from one thread | 240–270 ms | 1500 ms |
| 1,000,000 small jobs spawned from 1,000 jobs | 140 ms | 1500 ms |
| parallel loop over 16,000,000 floats | 5–14 ms | 200 ms |
| task graph of 10,000 tasks in 100 layers | 12–16 ms | 300 ms |
| 2,000,000 pool allocations and frees | 30–35 ms | 400 ms |
| 4,000,000 linear allocations | 20 ms | 300 ms |
| save / load 100,000 records, binary | 65 / 90–115 ms | 1000 ms each |
| save 100,000 records as JSON / parse the 7 MB | 60–95 / 85–115 ms | 1000 ms each |
