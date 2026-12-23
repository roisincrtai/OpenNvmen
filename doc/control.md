# Control

Every program built with Open Numen can be driven from outside while its window is shown. This is how the tests play and check a program, and how tools and scripts automate it.

## Sessions and sockets

- A program starts as a named session, `--session NAME`; the name is 1 to 40 letters, digits, `-`, `_` or `.`. The default is `default`.
- A program never takes focus and never covers another program's window: its window sits at a level below normal windows, the program is never activated, and it never becomes the key window. Input for tests comes through control commands.
- The program listens on a Unix domain socket at `$TMPDIR/open-numen-UID/NAME.sock`. The folder and the socket can be opened only by the user who started the program.
- Two programs cannot share a session. A socket file left by a program that ended is replaced.

## Requests and answers

- A request is one line of text: a command and its arguments, separated by spaces. An argument with spaces, quotes or backslashes is written in double quotes, with `\"` and `\\` inside.
- The answer is one line of JSON. It begins `{"ok":true` when the command succeeded, or is `{"ok":false,"error":"..."}`.
- Commands are carried out on the program's main thread between frames, so an answer always describes a whole frame.
- A program that does not answer within 10 seconds gives the error `the program gave no answer in time`.

## Commands every program answers

| Command | Answer |
|---|---|
| `ping` | `{"ok":true}` |
| `status` | engine, version, session, title, graphics (`metal` or `opengl`), frames drawn, seconds running, window size in points, picture size in pixels, scale, whether the window is visible, whether the program is active (always false), the window level (below normal) |
| `pixel X Y` | `rgba` of the pixel at X, Y, counted in pixels from the top left |
| `screenshot PATH` | writes the picture as a PNG file at its full pixel size; answers the path and size |
| `resize WIDTH HEIGHT` | sets the window's content size in points |
| `quit` | answers, then ends the program |

A program adds its own commands with `Host.handle(name) { arguments in ... }`.

## The numen tool

```
numen [--session NAME] COMMAND [ARGUMENT...]
numen sessions
```

It prints the answer. Its exit status is 0 when the answer is ok, 1 when the answer is an error, 2 when no program runs as the session, and 3 when the program gave no answer. `numen sessions` lists the sessions that answer.
