hxuml for Windows (64-bit), portable

Nothing to install. Unzip this folder anywhere (a USB stick is fine) and run
hxuml.exe from it. Moving or copying the folder keeps it working; to remove
hxuml, delete the folder.

  hxuml.exe                the editor (double-click it, or drop a .hxuml file on it)
  hxuml-cli.exe            the command line, for scripts and AI agents
  fonts\                   the fonts it draws and exports with (Liberation Sans,
                           SIL Open Font License, see fonts\OFL.txt)
  AGENTS.md                the .hxuml file format, written for AI agents and people
  README.md                features, mouse and keyboard
  tutorials\               the lessons in Help > Tutorial (plain-text scripts)
  LICENSE                  CC0 1.0: public domain, no conditions
  examples\                one example of each kind of diagram

From a command prompt in this folder:

  hxuml-cli --check diagram.hxuml
  hxuml-cli --export diagram.svg diagram.hxuml
  hxuml-cli --export diagram.png diagram.hxuml --scale 3
  hxuml-cli --help

hxuml keeps no settings, writes nothing to the registry, and writes nothing
outside the files you open, save or export. It runs on 64-bit Windows 10 and 11
later with an OpenGL 2 graphics driver.

Windows may warn that the program is from an unknown publisher, because it
isn't signed. Choose "More info", then "Run anyway".

To use different fonts, replace fonts\sans.ttf, sans-bold.ttf and
sans-italic.ttf with other .ttf files of the same names.
