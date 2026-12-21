# hxuml

A UML and system-architecture diagram editor for Linux and Windows, with the
command line on macOS too. It's drawn
on the GPU with [hxui](https://github.com/MicrogarbageLabs/hxui) and has nothing locked away: saving, SVG and PNG
export, and the command line all just work.

![a class diagram](docs/class.png)

- **Diagrams:** class, object, sequence (with `alt`/`loop`/`opt` fragments
  and activation bars worked out from the calls and replies),
  state machine, activity (with decisions and fork/join), use case, component,
  deployment and system architecture. 26 shapes and 10 kinds of connector, and
  any shape can go in any diagram.
- **Plain-text files** (`.hxuml`) that read like a description, diff well in
  git, and are easy for an AI to write. See [AGENTS.md](AGENTS.md).
- **Sheets:** one file can hold a whole project, a diagram per sheet (the
  classes, the order flow, the deployment), each on its own tab.
- **Automatic layout:** leave positions out and hxuml places everything.
  Containers (packages, clouds, servers, boundaries) grow to fit what they hold.
- **Export** to SVG and PNG from the editor or from the command line, with no
  window needed (`hxuml --export out.svg in.hxuml`).
- **Works with AI:** Help > Copy Format Guide copies AGENTS.md to paste into a
  chat. Paste the answer onto the canvas with Ctrl+V. A file that changes on
  disk (because an agent edited it) reloads by itself.
- **Tutorials:** Help > Tutorial plays a lesson in the editor itself: a
  pointer glides to the palette, drags shapes in, types at a readable speed
  and connects them, with captions. Click or press a key to take over. They
  are plain-text scripts in `tutorials/`, so you or an AI can write more (see
  AGENTS.md).
- **Hardware acceleration:** hxui draws everything with OpenGL ES 2 on Linux and
  desktop OpenGL 2+ on Windows, anti-aliased, and only when something changes.

## Building

hxui is a sibling checkout (`../hxui`), or set `HXUI=path`. The tests run
through [hxci](https://github.com/MicrogarbageLabs/hxci), also a sibling
checkout (`../hxci`, or `HXCI=path`); `make` builds it for you.

```sh
make                 # build/hxuml: the editor and command line (Linux, X11/XWayland)
make win             # build/hxuml.exe (editor) and build/hxuml-cli.exe, cross-compiled with MinGW-w64
make test            # headless tests (sanitized) through hxci: in parallel, cached, one process each
make test-alone      # the same tests in one process, without hxci
make test-gui        # the editor driven by a recorded session: drag in, type, connect, save (needs a display)
make test-tutorials  # every tutorial played in real time, checking the diagram it leaves (needs a display)
make examples        # every example to build/examples/*.svg and *.png
make dist            # portable folders, .tar.gz and .zip for Linux and Windows in build/dist/
make dist-macos      # on a Mac: the command line as one universal binary (Apple Silicon and Intel)
```

### With hxide

[hxide](https://github.com/MicrogarbageLabs/hxide) builds, tests, debugs and
packages it from `hxuml.hxproj`, on Linux, for Linux and Windows. Open the
folder in hxide (`hxide -p .`) and press F5 to debug the editor, or:

```sh
hxide build                         # dist/editor/debug/hxuml
hxide test san                      # the tests, sanitized (the cli target)
hxide build release --all-targets   # hxuml, hxuml-cli, hxuml.exe, hxuml-cli.exe in dist/<target>/release/
hxide dist                          # the same portable packages as make dist, in dist/packages/
```

| Target | Builds |
|---|---|
| `editor` (the default) | `hxuml`: the editor and command line, X11 |
| `cli` | `hxuml-cli`: the command line alone; the tests build here |
| `editor-win`, `cli-win` | `hxuml.exe` and `hxuml-cli.exe`, with MinGW-w64 |

The Makefile stays for CI, the macOS package, and `test-gui`,
`test-tutorials` and `examples`.

On Windows under MSYS2 use `make win WIN_CC=gcc`. Nothing needs installing
beyond a C compiler: X11, EGL, GL and opengl32.dll are loaded at run time.
hxuml draws with the fonts in a `fonts/` folder beside the program (Liberation
Sans, under the SIL Open Font License, in [fonts/](fonts)), so it looks the same
everywhere. Without that folder it uses the system's (DejaVu, Noto or
Liberation on Linux, Segoe UI on Windows). `HXUML_FONT=file.ttf` overrides both.

## Portable packages

`make dist` builds `hxuml-linux-x86_64` and `hxuml-windows-x86_64` in
`build/dist/`, each also as a `.tar.gz` or `.zip`. Each is a folder that runs
where it's unpacked: the program, its fonts, AGENTS.md, this README and the
examples. hxuml keeps no settings and writes nothing outside the files you
open, save or export, so there is nothing else to carry. The Linux one needs
glibc 2.35 or newer and X11 or XWayland; the Windows one needs nothing but the
graphics driver.

## Using the editor

```sh
build/hxuml examples/sequence.hxuml
```

| Do this | To |
|---|---|
| Drag a shape from the left onto the canvas (or click it) | add a node |
| Double-click a node, or select it and press F2 or Enter | edit its text: the first line is the name, the rest are details, and a line `--` starts a new compartment. Ctrl+Enter or a click outside finishes, Esc cancels |
| Drag the blue dot beside a node onto another node | connect them with the connector chosen at the bottom of the palette |
| Drag the blue dot into empty space | make a new node of the same kind, connected |
| Double-click a line | edit its label (`from: 1` / `to: 0..*` lines add multiplicities) |
| Click a line, then drag a dot on it | bend it there; drag a square to move a bend, double-click a square to remove it, or right-click > Straighten to remove them all |
| Drag a node or a bend near to level or upright with what it's linked to | it snaps into line, and a pink guide shows what it lines up with (a node lines up by its centre) |
| Hold Shift while dragging | lock the drag: a node moves only across or only up and down; a bend lines up with its neighbours so the legs either side run level or upright |
| Right-click | change a line's kind, reverse it, route it at right angles; change a node's colour or shape |
| Drag a node into a package, cloud, server or boundary | put it inside; drag it out to take it out |
| Drag a sequence message up or down | move it (the messages after it follow) |
| Wheel, Shift+wheel, middle-drag or Space+drag | pan |
| Ctrl+wheel, Ctrl+= / Ctrl+-, Ctrl+0, Ctrl+9 | zoom, actual size, fit |
| Ctrl+L | lay everything out again |
| Ctrl+C / Ctrl+V | copy and paste as `.hxuml` text, so you can paste between files or from an AI |
| Ctrl+Z / Ctrl+Y, Ctrl+D, Delete, arrow keys | undo and redo, duplicate, delete, nudge (Shift: 10 at a time) |
| Ctrl+S, Ctrl+E, Ctrl+Shift+E | save, export SVG, export PNG (of the sheet on show) |
| Ctrl+T, or + beside the tabs | a new sheet in the same file |
| Click a tab, Ctrl+Tab / Ctrl+Shift+Tab, or the wheel over the tabs | go to another sheet |
| Double-click a tab, or right-click it | rename it; delete it with its × or the menu |
| Drag a tab, or Ctrl+Shift+PgUp / PgDn | put the sheets in another order |

Open, Save As and Export ask for the file in a box in the window, the same on
every system: type a path (Tab completes) or pick from the folder listed below
it, and jump with the buttons along the bottom to Home, Documents, the Desktop
or, on Windows, a drive. Saving over a file that's already there asks first. New,
Open, Reload, Quit and closing the window ask whether to save unsaved changes.

## The command line

```sh
hxuml --check diagram.hxuml              # problems, by line; exit 1 if any
hxuml --export diagram.svg diagram.hxuml
hxuml --export diagram.png diagram.hxuml --scale 3
hxuml --export shop.svg shop.hxuml       # a file of sheets: shop-Classes.svg, shop-Order-flow.svg...
hxuml --export flow.svg shop.hxuml --sheet "Order flow"
hxuml --layout diagram.hxuml             # positions filled in, to stdout
cat diagram.hxuml | hxuml --export out.svg -
hxuml --play tutorials/state-machine.rec # open the editor and play a tutorial
```

## Status

Version 0.3. It works and is tested on Linux (X11) and with the Windows build
under Wine; it hasn't been tried on a real Windows machine yet. On macOS the
command line runs, with its tests, on Apple Silicon and Intel Macs in CI; the
editor needs a macOS platform in hxui, which it doesn't have yet. Not done yet:
rich text.

## Releases and nightlies

Portable packages for Linux and Windows, and the macOS command line, are on the
[releases page](https://github.com/MicrogarbageLabs/hxuml/releases). Pushing a
tag `v*` builds and publishes a release; the `nightly` pre-release is rebuilt
from `main` every day it changes (see `.github/workflows/build.yml`).

## License

hxuml is dedicated to the public domain under
[CC0 1.0 Universal](LICENSE): use, change and share it for anything, with no
conditions and no warranty. The same goes for hxui. The bundled fonts in
`fonts/` (Liberation Sans) keep their own license, the SIL Open Font License
([fonts/OFL.txt](fonts/OFL.txt)), which also lets them be shared freely.
