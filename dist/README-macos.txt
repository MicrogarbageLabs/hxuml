hxuml for macOS (Apple Silicon and Intel), command line

Nothing to install. Unpack this folder anywhere and run the program from it.
One binary runs natively on both Apple Silicon and Intel Macs, macOS 11 or
later. This is the command line only: the editor window isn't on macOS yet.

  hxuml                    check, lay out and export diagrams
  fonts/                   the fonts it exports with (Liberation Sans,
                           SIL Open Font License, see fonts/OFL.txt)
  AGENTS.md                the .hxuml file format, written for AI agents and people
  README.md                everything hxuml does
  LICENSE                  CC0 1.0: public domain, no conditions
  examples/                one example of each kind of diagram

In Terminal, in this folder:

  ./hxuml --check examples/class.hxuml
  ./hxuml --export class.svg examples/class.hxuml
  ./hxuml --export class.png examples/class.hxuml --scale 3
  ./hxuml --help

The program isn't signed by an Apple developer, so macOS stops a copy
downloaded with a browser ("cannot be verified"). Either take the mark off
the folder once:

  xattr -dr com.apple.quarantine .

or try to run it, then allow it in System Settings > Privacy & Security.

hxuml keeps no settings and writes nothing outside the files you check,
lay out or export.
