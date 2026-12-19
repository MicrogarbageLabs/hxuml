# hxuml -- UML and architecture diagrams, drawn on the GPU with hxui.
# hxui is a sibling checkout (../hxui) unless HXUI says otherwise.
#
#   make             build/hxuml: the editor and the command line (Linux, X11)
#   make test        the format, layout and export tests (sanitized), and every example checked
#   make test-gui    the editor driven by tests/edit.rec (drag in, type, connect, relabel, save); needs a display
#   make test-tutorials  every tutorial played in real time (about 1.5 minutes): it must miss nothing
#                    and leave the diagram it describes; needs a display
#   make examples    every example exported to build/examples/*.svg and *.png
#   make win         build/hxuml.exe (the editor) and build/hxuml-cli.exe (the command line) for
#                    Windows, cross-compiled with MinGW-w64; on Windows under MSYS2: make win WIN_CC=gcc
#   make cli         build/hxuml-cli: the command line alone, no window (needs no display)
#   make dist        build/dist/hxuml-linux-x86_64/ and hxuml-windows-x86_64/ (plus .tar.gz and .zip):
#                    portable folders that run where they are unpacked, with the fonts beside the program

CC     ?= cc
CFLAGS ?= -O2
WARN   := -std=c11 -Wall -Wextra -Wshadow
HXUI   ?= ../hxui
INC    := -Isrc -I$(HXUI)/include -I$(HXUI)/src
B      := build
SAN    := -O1 -g -fsanitize=address,undefined

ENGINE := src/doc.c src/diagram.c src/export.c src/png.c src/util.c
GUI    := src/app.c src/chrome.c src/canvas.c src/editor.c src/filedlg.c src/tutorial.c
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

$(B)/test: tests/test.c $(ENGINE) $(HDRS) | $(B)
	$(CC) $(WARN) $(SAN) $(INC) tests/test.c $(ENGINE) -lm -o $@

$(B)/hxuml-san: src/main.c $(ENGINE) $(HDRS) | $(B)
	$(CC) $(WARN) $(SAN) $(INC) -DHXUML_NO_GUI src/main.c $(ENGINE) -lm -o $@

test: $(B)/test $(B)/hxuml-san
	$(B)/test
	@for f in examples/*.hxuml; do $(B)/hxuml-san --check $$f || exit 1; done

test-gui: $(B)/hxuml
	rm -f $(B)/t1.hxuml
	HXUML_DUMP=1 HXUML_NO_NATIVE_DIALOG=1 $(B)/hxuml --replay tests/edit.rec --shot $(B)/test-gui.png 2> $(B)/test-gui.out
	grep -q 'edge Order ..|> Payable "implements"' $(B)/t1.hxuml
	grep -q '^| + total(): Money' $(B)/t1.hxuml
	grep -q '^status: saved t1.hxuml' $(B)/test-gui.out
	@echo "test-gui: ok (screenshot in $(B)/test-gui.png)"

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

clean:
	rm -rf $(B)

.PHONY: all cli win test test-gui test-tutorials examples dist dist-linux dist-win clean
