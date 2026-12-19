hxuml for Linux (x86-64), portable

Nothing to install. Unpack this folder anywhere (a USB stick is fine) and run
the program from it. Moving or copying the folder keeps it working; to remove
hxuml, delete the folder.

  hxuml                    the editor and the command line, in one program
  fonts/                   the fonts it draws and exports with (Liberation Sans,
                           SIL Open Font License, see fonts/OFL.txt)
  AGENTS.md                the .hxuml file format, written for AI agents and people
  README.md                features, mouse and keyboard
  tutorials/               the lessons in Help > Tutorial (plain-text scripts)
  LICENSE                  CC0 1.0: public domain, no conditions
  examples/                one example of each kind of diagram

Run the editor:

  ./hxuml
  ./hxuml examples/sequence.hxuml

Use it from the command line (no window needed):

  ./hxuml --check diagram.hxuml
  ./hxuml --export diagram.svg diagram.hxuml
  ./hxuml --export diagram.png diagram.hxuml --scale 3
  ./hxuml --help

hxuml keeps no settings and writes nothing outside the files you open, save
or export. It needs only what every Linux desktop has: glibc 2.35 or newer
(Ubuntu 22.04, Debian 12, Fedora 36 and later) and an X11 or XWayland
session with OpenGL ES 2 drivers. Open and Save use zenity or kdialog if one
is installed; otherwise the file name is asked for in the window.

To use different fonts, replace fonts/sans.ttf, sans-bold.ttf and
sans-italic.ttf with other .ttf files of the same names.
