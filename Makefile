# hxuml -- UML and architecture diagrams, drawn on the GPU with hxui.
# hxui is a sibling checkout (../hxui) unless HXUI says otherwise, and so is
# hxci, the test runner (../hxci, or HXCI=path).
#
#   make             build/hxuml: the editor and the command line (Linux, X11)
#   make test        the format, layout and export tests (sanitized), run by hxci, and every example
#                    checked; HXCI_ARGS adds options (--affected, --junit FILE, -j N)
#   make test-alone  the same tests without hxci: one process, every test, in order
#   make test-gui    the editor driven by tests/edit.rec (drag in, type, connect, relabel, save)
#                    tests/sheets.rec (add, rename, reorder sheets) and tests/bends.rec (bend
#                    points: make, move, remove, carry along), tests/lock.rec (Shift
#                    locks a drag to an axis), tests/align.rec (drags line up with what they're
#                    linked to), tests/files.rec (New, Open, Save As); needs a display
#   make test-tutorials  every tutorial played in real time (about 1.5 minutes): it must miss nothing
#                    and leave the diagram it describes; needs a display
#   make examples    every example exported to build/examples/*.svg and *.png
#   make win         build/hxuml.exe (the editor) and build/hxuml-cli.exe (the command line) for
#                    Windows, cross-compiled with MinGW-w64; on Windows under MSYS2: make win WIN_CC=gcc
#   make cli         build/hxuml-cli: the command line alone, no window (needs no display)
#   make dist        build/dist/hxuml-linux-x86_64/ and hxuml-windows-x86_64/ (plus .tar.gz and .zip):
#                    portable folders that run where they are unpacked, with the fonts beside the program
#   make dist-macos  build/dist/hxuml-macos/ (plus .tar.gz), on a Mac: the command line alone (no
#                    editor yet), one universal binary for Apple Silicon and Intel

CC     ?= cc
CFLAGS ?= -O2
WARN   := -std=c11 -Wall -Wextra -Wshadow
HXUI   ?= ../hxui
HXCI   ?= ../hxci
INC    := -Isrc -I$(HXUI)/include -I$(HXUI)/src
B      := build
SAN    := -O1 -g -fsanitize=address,undefined

ENGINE := src/doc.c src/diagram.c src/export.c src/png.c src/util.c
GUI    := src/app.c src/chrome.c src/canvas.c src/editor.c src/filedlg.c src/tutorial.c src/sheets.c
HXCORE := $(HXUI)/src/hxu_core.c $(HXUI)/src/hxu_record.c $(HXUI)/src/hxu_text.c $(HXUI)/src/hxu_path.c
X11    := $(HXUI)/src/plat_x11.c $(HXUI)/src/gfx_gles2.c
WIN    := $(HXUI)/src/plat_win32.c $(HXUI)/src/gfx_gles2.c
WIN_CC ?= x86_64-w64-mingw32-gcc
WIN_STRIP ?= x86_64-w64-mingw32-strip
HDRS   := src/*.h

all: $(B)/hxuml

$(B):
	mkdir -p $(B)

$(B)/hxuml: src/main.c $(ENGINE) $(GUI) $(HDRS) | $(B)
	$(CC) $(WARN) $(CFLAGS) $(INC) src/main.c $(ENGINE) $(GUI) $(HXCORE) $(X11) -ldl -lpthread -lm -o $@

cli: $(B)/hxuml-cli
$(B)/hxuml-cli: src/main.c $(ENGINE) $(HDRS) | $(B)
	$(CC) $(WARN) $(CFLAGS) $(INC) -DHXUML_NO_GUI src/main.c $(ENGINE) -lm -o $@

win: | $(B)
	$(WIN_CC) $(WARN) $(CFLAGS) $(INC) src/main.c $(ENGINE) $(GUI) $(HXCORE) $(WIN) -static -mwindows -lgdi32 -luser32 -lm -o $(B)/hxuml.exe
	$(WIN_CC) $(WARN) $(CFLAGS) $(INC) -DHXUML_NO_GUI src/main.c $(ENGINE) -static -lm -o $(B)/hxuml-cli.exe

# The tests: hxtests binaries (hxci's harness), one object and depfile per
# source, so hxci can tell which tests a changed file reaches (--affected).
TEST_BIN := $(B)/tests/run_tests_hxuml
TEST_OBJ := $(patsubst %.c,$(B)/tests/obj/%.o,tests/test.c $(ENGINE))

$(B)/tests/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(WARN) $(SAN) $(INC) -I$(HXCI)/include -MD -MP -c $< -o $@

$(TEST_BIN): $(TEST_OBJ)
	$(CC) $(SAN) $(TEST_OBJ) -lm -o $@

-include $(TEST_OBJ:.o=.d)

# hxci itself, built from its sources (its own ./build.sh also runs its self-tests)
HXCI_SRC := $(filter-out $(HXCI)/src/plat_win32.c,$(wildcard $(HXCI)/src/*.c))
$(B)/hxci: $(HXCI_SRC) | $(B)
	@test -n "$(HXCI_SRC)" || { echo "hxci not found at $(HXCI): clone it there, or set HXCI=path (make test-alone runs without it)"; exit 1; }
	$(CC) -std=c99 -O2 -I$(HXCI)/include $(HXCI_SRC) -pthread -o $@

$(B)/hxuml-san: src/main.c $(ENGINE) $(HDRS) | $(B)
	$(CC) $(WARN) $(SAN) $(INC) -DHXUML_NO_GUI src/main.c $(ENGINE) -lm -o $@

test: $(TEST_BIN) $(B)/hxuml-san $(B)/hxci
	$(B)/hxci run $(HXCI_ARGS)
	@for f in examples/*.hxuml; do $(B)/hxuml-san --check $$f || exit 1; done

test-alone: $(TEST_BIN) $(B)/hxuml-san
	$(TEST_BIN)
	@for f in examples/*.hxuml; do $(B)/hxuml-san --check $$f || exit 1; done

test-gui: $(B)/hxuml
	rm -f $(B)/t1.hxuml
	HXUML_DUMP=1 $(B)/hxuml --replay tests/edit.rec --shot $(B)/test-gui.png 2> $(B)/test-gui.out
	grep -q 'edge Order ..|> Payable "implements"' $(B)/t1.hxuml
	grep -q '^| + total(): Money' $(B)/t1.hxuml
	grep -q '^status: saved t1.hxuml' $(B)/test-gui.out
	HXUML_DUMP=1 $(B)/hxuml examples/class.hxuml --replay tests/sheets.rec --shot $(B)/test-sheets.png 2> $(B)/test-sheets.out
	grep -q '^sheet "Order states"' $(B)/test-sheets.out
	grep -q '^sheets: 3, showing 1' $(B)/test-sheets.out
	grep -q '^node Customer class' $(B)/test-sheets.out
	HXUML_DUMP=1 $(B)/hxuml tests/bends.hxuml --replay tests/bends.rec --shot $(B)/test-bends.png 2> $(B)/test-bends.out
	grep -q '^edge A -> B via 330 310$$' $(B)/test-bends.out
	HXUML_DUMP=1 $(B)/hxuml tests/bends.hxuml --replay tests/lock.rec --shot $(B)/test-lock.png 2> $(B)/test-lock.out
	grep -q '^edge A -> B via 80 250$$' $(B)/test-lock.out
	grep -q '^node D text "there" at 220 300$$' $(B)/test-lock.out
	HXUML_DUMP=1 $(B)/hxuml tests/align.hxuml --replay tests/align.rec --shot $(B)/test-align.png 2> $(B)/test-align.out
	grep -q '^node E rect "small" at 300 45 size 50 30$$' $(B)/test-align.out
	grep -q '^edge A -> E via 80 200$$' $(B)/test-align.out
	cp examples/class.hxuml $(B)/files.hxuml
	HXUML_DUMP=1 $(B)/hxuml $(B)/files.hxuml --replay tests/files.rec --shot $(B)/test-files.png 2> $(B)/test-files.out
	grep -q '^node Order class' $(B)/test-files.out
	grep -q '^status: saved files.hxuml' $(B)/test-files.out
	@echo "test-gui: ok (screenshots in $(B)/test-gui.png, test-sheets.png, test-bends.png, test-lock.png, test-align.png and test-files.png)"

test-tutorials: $(B)/hxuml
	HXUML_DUMP=1 $(B)/hxuml --play tutorials/first-class-diagram.rec --shot $(B)/tut1.png 2> $(B)/tut1.out
	grep -q '^edge Customer -> Order "places"' $(B)/tut1.out
	grep -q '^| + placeOrder(): Order' $(B)/tut1.out
	grep -q '^status: Tutorial over' $(B)/tut1.out
	HXUML_DUMP=1 $(B)/hxuml --play tutorials/state-machine.rec --shot $(B)/tut2.png 2> $(B)/tut2.out
	grep -q '^diagram state' $(B)/tut2.out
	grep -q '^edge Running -> End "finish \[all done\] / save"' $(B)/tut2.out
	grep -q '^| entry / start timer' $(B)/tut2.out
	@echo "test-tutorials: ok"

examples: $(B)/hxuml-cli
	mkdir -p $(B)/examples
	@for f in examples/*.hxuml; do n=$$(basename $$f .hxuml); \
		$(B)/hxuml-cli --export $(B)/examples/$$n.svg $$f && \
		$(B)/hxuml-cli --export $(B)/examples/$$n.png $$f && echo "$$n: svg, png"; done

# A portable folder: the program, its fonts, the format guide and the examples.
# Nothing is installed and nothing is read from outside it except the system's
# graphics drivers (and, on Linux, X11). DOCS is what every package carries.
DOCS := AGENTS.md README.md LICENSE examples docs tutorials
LINUX_PKG := $(B)/dist/hxuml-linux-x86_64
WIN_PKG   := $(B)/dist/hxuml-windows-x86_64

dist: dist-linux dist-win

dist-linux: $(B)/hxuml
	rm -rf $(LINUX_PKG) && mkdir -p $(LINUX_PKG)
	cp $(B)/hxuml $(LINUX_PKG)/ && strip $(LINUX_PKG)/hxuml
	cp -r fonts $(DOCS) $(LINUX_PKG)/
	cp dist/README-linux.txt $(LINUX_PKG)/README.txt
	cd $(B)/dist && tar czf hxuml-linux-x86_64.tar.gz hxuml-linux-x86_64
	@echo "dist: $(LINUX_PKG) and $(LINUX_PKG).tar.gz"

dist-win: win
	rm -rf $(WIN_PKG) && mkdir -p $(WIN_PKG)
	cp $(B)/hxuml.exe $(B)/hxuml-cli.exe $(WIN_PKG)/
	$(WIN_STRIP) $(WIN_PKG)/hxuml.exe $(WIN_PKG)/hxuml-cli.exe
	cp -r fonts $(DOCS) $(WIN_PKG)/
	sed 's/$$/\r/' dist/README-windows.txt > $(WIN_PKG)/README.txt
	cd $(B)/dist && rm -f hxuml-windows-x86_64.zip && zip -qr hxuml-windows-x86_64.zip hxuml-windows-x86_64
	@echo "dist: $(WIN_PKG) and $(WIN_PKG).zip"

# macOS: the command line only, since hxui has no macOS window yet. One binary
# holds both architectures; macOS 11 is the first with Apple Silicon. The
# linker signs it ad hoc, which arm64 requires; strip breaks that, so it is
# signed again.
MAC_ARCHS ?= -arch arm64 -arch x86_64
MAC_PKG   := $(B)/dist/hxuml-macos

dist-macos: | $(B)
	rm -rf $(MAC_PKG) && mkdir -p $(MAC_PKG)
	$(CC) $(WARN) $(CFLAGS) $(MAC_ARCHS) -mmacosx-version-min=11.0 $(INC) -DHXUML_NO_GUI src/main.c $(ENGINE) -lm -o $(MAC_PKG)/hxuml
	strip -x $(MAC_PKG)/hxuml && codesign --force --sign - $(MAC_PKG)/hxuml
	cp -r fonts AGENTS.md README.md LICENSE examples docs $(MAC_PKG)/
	cp dist/README-macos.txt $(MAC_PKG)/README.txt
	cd $(B)/dist && tar czf hxuml-macos.tar.gz hxuml-macos
	@echo "dist: $(MAC_PKG) and $(MAC_PKG).tar.gz ($$(lipo -archs $(MAC_PKG)/hxuml))"

clean:
	rm -rf $(B)

.PHONY: all cli win test test-alone test-gui test-tutorials examples dist dist-linux dist-win dist-macos clean
