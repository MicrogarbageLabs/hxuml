# hxuml -- UML and architecture diagrams, drawn on the GPU with hxui.
# hxui is a sibling checkout (../hxui) unless HXUI says otherwise.
#
#   make             build/hxuml: the editor and the command line (Linux, X11)
#   make test        the format, layout and export tests (sanitized), and every example checked
#   make test-gui    the editor driven by tests/edit.rec (drag in, type, connect, relabel, save); needs a display
#   make examples    every example exported to build/examples/*.svg and *.png
#   make win         build/hxuml.exe (the editor) and build/hxuml-cli.exe (the command line) for
#                    Windows, cross-compiled with MinGW-w64; on Windows under MSYS2: make win WIN_CC=gcc
#   make cli         build/hxuml-cli: the command line alone, no window (needs no display)
#   make dist        build/dist/: the program, AGENTS.md and the examples, ready to copy

CC     ?= cc
CFLAGS ?= -O2
WARN   := -std=c11 -Wall -Wextra -Wshadow
HXUI   ?= ../hxui
INC    := -Isrc -I$(HXUI)/include -I$(HXUI)/src
B      := build
SAN    := -O1 -g -fsanitize=address,undefined

ENGINE := src/doc.c src/diagram.c src/export.c src/png.c src/util.c
GUI    := src/app.c src/chrome.c src/canvas.c src/editor.c src/filedlg.c
HXCORE := $(HXUI)/src/hxu_core.c $(HXUI)/src/hxu_record.c $(HXUI)/src/hxu_text.c $(HXUI)/src/hxu_path.c
X11    := $(HXUI)/src/plat_x11.c $(HXUI)/src/gfx_gles2.c
WIN    := $(HXUI)/src/plat_win32.c $(HXUI)/src/gfx_gles2.c
WIN_CC ?= x86_64-w64-mingw32-gcc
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

examples: $(B)/hxuml-cli
	mkdir -p $(B)/examples
	@for f in examples/*.hxuml; do n=$$(basename $$f .hxuml); \
		$(B)/hxuml-cli --export $(B)/examples/$$n.svg $$f && \
		$(B)/hxuml-cli --export $(B)/examples/$$n.png $$f && echo "$$n: svg, png"; done

dist: $(B)/hxuml
	rm -rf $(B)/dist && mkdir -p $(B)/dist
	cp $(B)/hxuml AGENTS.md README.md $(B)/dist/
	cp -r examples $(B)/dist/

clean:
	rm -rf $(B)

.PHONY: all cli win test test-gui examples dist clean
