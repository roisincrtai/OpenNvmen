#include "../check.hpp"
#include "files.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <format>
#include <random>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace numen;
using numen::testing::check;

namespace {

std::filesystem::path scratch;

std::vector<std::byte> bytesOf(std::string_view text) {
    auto *p = reinterpret_cast<const std::byte *>(text.data());
    return {p, p + text.size()};
}

std::vector<std::byte> pattern(std::size_t size, unsigned seed) {
    std::vector<std::byte> bytes(size);
    std::mt19937 random(seed);
    for (auto &b : bytes) b = std::byte(random());
    return bytes;
}

bool same(std::span<const std::byte> a, std::span<const std::byte> b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin());
}

void paths() {
    check(normalizePath("a/b/c").value() == "a/b/c", "a plain path");
    check(normalizePath("/a//b/./c/").value() == "a/b/c", "slashes and dots are tidied");
    check(normalizePath("a\\b\\c").value() == "a/b/c", "backslashes become slashes");
    check(normalizePath("a/b/../c").value() == "a/c", "a parent step is resolved");
    check(normalizePath("").value().empty() && normalizePath("/").value().empty() && normalizePath(".").value().empty(), "the root");
    check(!normalizePath("..") && !normalizePath("a/../../b") && !normalizePath("/../etc/passwd"), "a path cannot leave its root");
    check(!normalizePath(std::string_view("a\0b", 3)), "a zero byte is refused");
    check(joinPath("a", "b") == "a/b" && joinPath("", "b") == "b" && joinPath("a/", "/b") == "a/b" && joinPath("a", "") == "a", "join");
    check(parentPath("a/b/c.txt") == "a/b" && parentPath("c.txt").empty(), "parent");
    check(fileName("a/b/c.txt") == "c.txt" && fileName("c") == "c", "file name");
    check(fileExtension("a/b/c.tar.gz") == "gz" && fileExtension("a/.hidden").empty() && fileExtension("a.b/c").empty(), "extension");
}

void nativeFiles() {
    auto path = scratch / "native.bin";
    auto data = pattern(100000, 1);
    check(writeFileBytes(path, data).ok(), "write a file");
    auto read = readFileBytes(path);
    check(read && same(*read, data), "read it back");
    check(writeFileBytes(path, bytesOf("short")).ok() && readFileBytes(path)->size() == 5, "a write replaces the whole file");
    auto missing = readFileBytes(scratch / "missing.bin");
    check(!missing && missing.error().code == Errc::NotFound, "a missing file is not found");
    check(!readFileBytes(scratch), "a folder cannot be read as a file");
    check(!writeFileBytes(scratch / "no" / "such" / "folder.bin", data), "writing into a missing folder fails");
    bool leftovers = false;
    for (auto &entry : std::filesystem::directory_iterator(scratch))
        if (entry.path().string().find(".writing-") != std::string::npos) leftovers = true;
    check(!leftovers, "no temporary files are left behind");

    check(writeFileBytes(path, data).ok(), "rewrite");
    auto mapped = MappedFile::open(path);
    check(mapped && mapped->mapped() && same(mapped->bytes(), data), "a mapped file shows the contents");
    MappedFile moved = std::move(*mapped);
    check(moved.size() == data.size() && !mapped->mapped(), "a mapping can be moved");
    auto empty = scratch / "empty.bin";
    check(writeFileBytes(empty, {}).ok(), "write an empty file");
    auto mappedEmpty = MappedFile::open(empty);
    check(mappedEmpty && mappedEmpty->size() == 0 && mappedEmpty->bytes().empty(), "an empty file maps to nothing");
    check(!MappedFile::open(scratch / "missing.bin") && !MappedFile::open(scratch), "missing files and folders cannot be mapped");
    auto blob = mapFile(path);
    check(blob && same(blob->bytes(), data), "a mapped blob");
    Blob part = blob->slice(10, 20);
    check(part.size() == 20 && part.data() == blob->data() + 10 && part.owners() >= 2, "a slice shares its owner");
    check(blob->slice(200000, 5).empty() && blob->slice(99990, 50).size() == 10, "slices are clipped");
    check(Blob::fromText("hello").text() == "hello", "a blob from text");
}

void folders() {
    auto root = scratch / "folder";
    FolderFileSystem fs(root, true, 1024);
    auto small = bytesOf("small file");
    auto large = pattern(50000, 2);
    check(fs.save("docs/readme.txt", small).ok() && fs.save("data/levels/one.bin", large).ok(), "saving makes folders");
    check(fs.saveText("data/note.txt", "note").ok(), "save text");
    auto loaded = fs.load("docs/readme.txt");
    check(loaded && same(loaded->bytes(), small), "a small file is read");
    auto big = fs.load("/data/./levels/one.bin");
    check(big && same(big->bytes(), large), "a large file is mapped");
    check(fs.loadText("data/note.txt").value() == "note", "load text");
    auto info = fs.stat("data/levels/one.bin");
    check(info && info->kind == EntryKind::File && info->size == 50000 && info->modified > 0 && info->path == "data/levels/one.bin",
          "stat a file");
    check(fs.stat("data")->kind == EntryKind::Folder, "stat a folder");
    check(!fs.exists("nothing") && fs.exists("docs"), "exists");
    auto listing = fs.list("data");
    check(listing && listing->size() == 2 && (*listing)[0].path == "data/levels" && (*listing)[0].kind == EntryKind::Folder &&
              (*listing)[1].path == "data/note.txt",
          "a listing is sorted and knows folders");
    auto everything = fs.listAll();
    check(everything && everything->size() == 6, "listAll walks every folder");
    check(!fs.list("missing") && fs.list("missing").error().code == Errc::NotFound, "listing a missing folder");
    check(!fs.load("../outside.txt") && !fs.save("../outside.txt", small), "paths cannot leave the root");
    check(!fs.load("docs"), "a folder cannot be loaded");
    check(fs.remove("data/note.txt").ok() && !fs.exists("data/note.txt"), "remove a file");
    check(fs.remove("data/note.txt").error().code == Errc::NotFound, "removing twice");
    check(!fs.remove(""), "the root cannot be removed");
    check(!fs.save("", small), "saving needs a name");
    FolderFileSystem readOnly(root, false);
    check(!readOnly.writable() && readOnly.save("x.txt", small).error().code == Errc::Unsupported, "a read-only folder refuses writes");
    check(readOnly.describe().find("folder") == 0, "a folder describes itself");
}

void packages() {
    PackageWriter writer;
    auto texture = pattern(70000, 3);
    check(writer.add("textures/stone.png", texture).ok(), "add a file");
    check(writer.addText("scripts/main.lua", "print('hello')").ok() && writer.addText("readme.txt", "").ok(), "add text and an empty file");
    check(writer.addText("textures/water/foam.png", "foam").ok(), "add a nested file");
    check(writer.addText("/textures//stone.png", "again").error().code == Errc::Exists, "a path is added once");
    check(!writer.addText("readme.txt/inner", "x") && !writer.addText("textures", "x"), "a path cannot be both a file and a folder");
    check(!writer.addText("", "x") && !writer.addText("../escape", "x"), "bad paths are refused");
    auto path = scratch / "test.numpack";
    check(writer.save(path).ok(), "save a package");

    auto package = PackageFileSystem::open(path);
    check(package && (*package)->files() == 4, "open a package");
    auto &p = **package;
    auto stone = p.load("textures/stone.png");
    check(stone && same(stone->bytes(), texture), "a packaged file is read");
    check(reinterpret_cast<std::uintptr_t>(stone->data()) % 16 == 0, "packaged files are aligned");
    check(p.loadText("scripts/main.lua").value() == "print('hello')" && p.load("readme.txt")->empty(), "text and empty files");
    check(!p.load("textures") && p.load("nothing").error().code == Errc::NotFound, "folders and missing files cannot be loaded");
    check(p.stat("textures")->kind == EntryKind::Folder && p.stat("textures/stone.png")->size == 70000, "stat inside a package");
    auto root = p.list("");
    check(root && root->size() == 3 && (*root)[0].path == "readme.txt" && (*root)[1].path == "scripts" && (*root)[2].path == "textures",
          "list the package root");
    auto textures = p.list("textures");
    check(textures && textures->size() == 2 && (*textures)[1].kind == EntryKind::Folder, "list a package folder");
    check(!p.list("scripts/main.lua") && !p.list("none"), "a file or missing folder cannot be listed");
    check(p.verify().ok() && !p.writable() && !p.save("x", {}), "a package verifies and cannot be written");

    auto bytes = writer.build();
    auto fromMemory = PackageFileSystem::fromBlob(Blob::fromVector(bytes), "memory package");
    check(fromMemory && (*fromMemory)->describe() == "memory package", "a package can live in memory");
    auto damaged = bytes;
    damaged[100] ^= std::byte(1);
    auto broken = PackageFileSystem::fromBlob(Blob::fromVector(damaged), "damaged");
    check(broken && (*broken)->load("textures/stone.png").error().code == Errc::Corrupt && !(*broken)->verify(),
          "damaged contents are found when read");
    auto badDirectory = bytes;
    badDirectory[bytes.size() - 3] ^= std::byte(4);
    check(!PackageFileSystem::fromBlob(Blob::fromVector(badDirectory), "x"), "a damaged directory is refused");
    check(!PackageFileSystem::fromBlob(Blob::fromText("not a package at all, really not"), "x"), "other files are refused");
    check(!PackageFileSystem::open(scratch / "missing.numpack"), "a missing package");

    std::mt19937_64 random(8);
    int opened = 0;
    for (int i = 0; i < 5000; ++i) {
        auto copy = bytes;
        std::size_t at = random() % 40;
        if (random() % 2) at = copy.size() - 1 - random() % 200;
        copy[at] = std::byte(random());
        if (random() % 4 == 0) copy.resize(random() % copy.size());
        auto result = PackageFileSystem::fromBlob(Blob::fromVector(copy), "fuzz");
        if (result) {
            ++opened;
            for (auto &entry : (*result)->listAll().valueOr(std::vector<FileEntry>{})) (void)(*result)->load(entry.path);
        }
    }
    check(true, std::format("5000 damaged packages open or fail without harm ({} opened)", opened));

    FolderFileSystem source(scratch / "folder");
    PackageWriter fromFolder;
    check(fromFolder.addAll(source, "data", "packed").ok() && fromFolder.files() == 1, "a folder can be packed");
    auto packed = PackageFileSystem::fromBlob(Blob::fromVector(fromFolder.build()), "packed");
    check(packed && (*packed)->exists("packed/levels/one.bin"), "packed files keep their place");

    PackageWriter many;
    for (int i = 0; i < 2000; ++i) (void)many.addText(std::format("many/{:04}/{}.txt", i % 37, i), std::to_string(i));
    auto manyPackage = PackageFileSystem::fromBlob(Blob::fromVector(many.build()), "many");
    bool allFound = manyPackage.ok();
    for (int i = 0; allFound && i < 2000; ++i)
        allFound = (*manyPackage)->loadText(std::format("many/{:04}/{}.txt", i % 37, i)).valueOr("") == std::to_string(i);
    check(allFound, "two thousand packaged files are all found");
    check((*manyPackage)->list("many")->size() == 37, "a package lists its folders once");
}

void mounts() {
    auto base = std::make_shared<FolderFileSystem>(scratch / "mount-base");
    auto mods = std::make_shared<FolderFileSystem>(scratch / "mount-mods");
    check(base->saveText("config.txt", "base config").ok() && base->saveText("data/level.txt", "base level").ok() &&
              base->saveText("data/only-base.txt", "b").ok(),
          "prepare the base folder");
    check(mods->saveText("level.txt", "mod level").ok() && mods->saveText("extra.txt", "extra").ok(), "prepare the mod folder");
    PackageWriter writer;
    (void)writer.addText("music/theme.ogg", "la la");
    (void)writer.addText("level.txt", "package level");
    auto package = PackageFileSystem::fromBlob(Blob::fromVector(writer.build()), "package").value();

    MountTable table;
    auto baseId = table.mount("", base);
    auto packageId = table.mount("data", package, 5);
    auto modId = table.mount("data", mods, 0);
    check(baseId && packageId && modId && table.mounts() == 3, "three mounts");
    check(!table.mount("../x", base) && !table.mount("x", nullptr), "bad mounts are refused");
    check(table.loadText("config.txt").value() == "base config", "a root mount serves the root");
    check(table.loadText("data/level.txt").value() == "package level", "a higher priority mount wins");
    check(table.loadText("data/extra.txt").value() == "extra", "a lower mount still serves what others lack");
    check(table.loadText("data/only-base.txt").value() == "b", "the root mount serves under other mount points");
    check(table.loadText("data/music/theme.ogg").value() == "la la", "a package mounted in a folder");
    check(table.where("data/level.txt").value() == "package", "where names the mount that serves a path");
    check(!table.load("data/none.txt") && table.load("data/none.txt").error().code == Errc::NotFound, "a missing path");
    auto data = table.list("data");
    std::vector<std::string> names;
    for (auto &e : *data) names.push_back(e.path);
    check(names == std::vector<std::string>{"data/extra.txt", "data/level.txt", "data/music", "data/only-base.txt"},
          "a listing merges every mount");
    check(table.stat("data/music")->kind == EntryKind::Folder && table.stat("data/level.txt")->path == "data/level.txt", "stat through mounts");

    auto nested = std::make_shared<FolderFileSystem>(scratch / "mount-nested");
    (void)nested->saveText("deep.txt", "deep");
    auto nestedId = table.mount("mods/pack/one", nested);
    auto root = table.list("");
    bool hasMods = std::any_of(root->begin(), root->end(), [](const FileEntry &e) { return e.path == "mods" && e.kind == EntryKind::Folder; });
    check(hasMods, "a deep mount point shows as a folder at the root");
    check(table.list("mods").value().front().path == "mods/pack", "and inside its parents");
    check(table.stat("mods/pack")->kind == EntryKind::Folder, "the folders above a mount point exist");
    check(table.loadText("mods/pack/one/deep.txt").value() == "deep", "a deep mount serves its files");

    check(table.writable() && table.saveText("data/saved.txt", "saved").ok(), "saves go to the first writable mount");
    check(mods->loadText("saved.txt").value() == "saved", "the save landed in the writable mod folder");
    check(table.remove("data/saved.txt").ok() && !mods->exists("saved.txt"), "remove through the table");

    check(table.unmount(*packageId) && !table.unmount(*packageId), "unmount once");
    check(table.loadText("data/level.txt").value() == "mod level", "after unmounting the next mount serves");
    auto again = table.mount("data", package, 0);
    check(table.loadText("data/level.txt").value() == "package level", "at equal priority the later mount wins");
    table.unmount(*again);
    table.unmount(*nestedId);

    std::atomic<bool> running{true};
    std::atomic<int> errors{0};
    std::vector<std::thread> readers;
    for (int t = 0; t < 6; ++t) {
        readers.emplace_back([&] {
            while (running) {
                auto text = table.loadText("config.txt");
                if (!text || *text != "base config") ++errors;
                auto level = table.loadText("data/level.txt");
                if (!level) ++errors;
            }
        });
    }
    for (int i = 0; i < 300; ++i) {
        auto id = table.mount("data", package, 10);
        if (id) table.unmount(*id);
    }
    running = false;
    for (auto &r : readers) r.join();
    check(errors == 0, "reads stay correct while mounts change on another thread");
}

void asyncLoading() {
    auto folder = std::make_shared<FolderFileSystem>(scratch / "async", true, 4096);
    for (int i = 0; i < 200; ++i) (void)folder->save(std::format("file{}.bin", i), pattern(std::size_t(100 + i * 97), unsigned(i)));
    JobSystem jobs(JobOptions{4});
    {
        AsyncLoader loader(folder, jobs);
        std::vector<LoadRequest> requests;
        for (int i = 0; i < 200; ++i) requests.push_back(loader.load(std::format("file{}.bin", i), Priority(i % 3)));
        auto missing = loader.load("missing.bin");
        for (auto &r : requests) r.wait(jobs);
        missing.wait(jobs);
        bool all = true;
        std::uint64_t total = 0;
        for (int i = 0; i < 200; ++i) {
            auto &r = requests[std::size_t(i)];
            all = all && r.state() == LoadState::Done && same(r.data().bytes(), pattern(std::size_t(100 + i * 97), unsigned(i)));
            total += std::uint64_t(100 + i * 97);
        }
        check(all, "two hundred files load on the job system");
        check(missing.state() == LoadState::Failed && missing.error().code == Errc::NotFound && missing.data().empty(),
              "a missing file fails its request");
        check(loader.bytesLoaded() == total && loader.completed() == 200 && loader.failed() == 1, "the loader counts its work");
        check(requests[0].path() == "file0.bin" && requests[0].finished(), "a request knows its path");
        loader.waitAll();
        check(loader.inFlight() == 0, "nothing is left in flight");
    }

    JobSystem single(JobOptions{1});
    AsyncLoader loader(folder, single);
    std::atomic<bool> release{false};
    std::atomic<bool> started{false};
    JobGroup blocker;
    single.submit(blocker, [&] {
        started = true;
        while (!release) std::this_thread::yield();
    });
    while (!started) std::this_thread::yield();
    std::thread outside([&] {
        auto first = loader.load("file1.bin");
        auto second = loader.load("file2.bin");
        check(second.cancel() && !second.cancel(), "a waiting request can be cancelled once");
        check(second.state() == LoadState::Cancelled && second.error().code == Errc::Cancelled, "a cancelled request says so");
        release = true;
        first.wait(single);
        check(first.state() == LoadState::Done && !first.cancel(), "a finished request cannot be cancelled");
    });
    outside.join();
    single.wait(blocker);

    std::atomic<int> callbacks{0};
    std::atomic<bool> onMain{true};
    auto withCallback = loader.load("file3.bin", Priority::High, [&](const LoadRequest &r) {
        if (!single.onMainThread()) onMain = false;
        if (r.state() == LoadState::Done) ++callbacks;
    });
    withCallback.wait(single);
    while (callbacks == 0) single.pumpMain();
    check(callbacks == 1 && onMain, "a completion callback runs on the main thread");
    LoadRequest none;
    check(!none.valid() && none.state() == LoadState::Failed && none.error().code == Errc::Invalid, "an empty request");
}

}

int main() {
    scratch = std::filesystem::temp_directory_path() / std::format("numen-files-{}", ::getpid());
    std::filesystem::remove_all(scratch);
    std::filesystem::create_directories(scratch);
    paths();
    nativeFiles();
    folders();
    packages();
    mounts();
    asyncLoading();
    std::filesystem::remove_all(scratch);
    return numen::testing::finish("files");
}
