COMMON_CFLAGS := -std=c11 \
	-D_DEFAULT_SOURCE \
	-Wall \
	-Wextra \
	-pedantic \
	-fdiagnostics-color=always \
	-fno-common \
	-Winit-self \
	-Wfloat-equal \
	-Wundef \
	-Wshadow \
	-Wpointer-arith \
	-Wcast-align \
	-Wstrict-prototypes \
	-Wstrict-overflow=5 \
	-Wwrite-strings \
	-Waggregate-return \
	-Wcast-qual \
	-Wswitch-default \
	-Wswitch-enum \
	-Wconversion \
	-Wno-ignored-qualifiers \
	-Wno-aggregate-return

SANITIZERS := -fsanitize=address,undefined

DEBUG_CFLAGS := -g -O0 $(SANITIZERS) -DDEBUG

# Keep debug symbols, packaging tools split them into their own package
RELEASE_CFLAGS := -O2 -DNDEBUG -g

# Allow packagers to introduce their own flags
DISTRO_CFLAGS := $(CFLAGS)

# ------------------

##P ERR_ON_WARN - 0 to keep warnings non-fatal (default: 1)
ERR_ON_WARN ?= 1
ifeq ($(ERR_ON_WARN),1)
    COMMON_CFLAGS += -Werror
endif

##P BUILD_TYPE  - 'debug' for sanitizers (default: 'release')
BUILD_TYPE ?= release
ifeq ($(BUILD_TYPE),debug)
    CFLAGS := $(COMMON_CFLAGS) $(DEBUG_CFLAGS) $(DISTRO_CFLAGS)
    LDFLAGS += $(SANITIZERS)
else
    CFLAGS := $(COMMON_CFLAGS) $(RELEASE_CFLAGS) $(DISTRO_CFLAGS)
endif

##P STATIC      - 1 to link the dependencies statically (default: 0)
STATIC ?= 0

DEPS := wayland-client cairo xkbcommon

ifeq ($(STATIC),1)
    LDFLAGS += -static
    DEPS_CFLAGS := $(shell pkg-config --static --cflags $(DEPS))
    # cairo advertises its Xlib and XCB backends in Libs.private. dewsesh never
    # calls them, and Alpine ships no libXau.a, so the link would fail on a
    # library the binary does not use.
    X11_LIBS := -lX11 -lXext -lXrender -lXau -lXdmcp -lxcb -lxcb-render -lxcb-shm
    DEPS_LIBS := $(filter-out $(X11_LIBS),$(shell pkg-config --static --libs $(DEPS)))
else
    DEPS_CFLAGS := $(shell pkg-config --cflags $(DEPS))
    DEPS_LIBS := $(shell pkg-config --libs $(DEPS))
endif

# ------------------

##P VERSION     - version number in help and manpages (default: 'v0.0.0')
VERSION ?= v0.0.0

##P SHA         - SHA hash in help and manpages (default: 'dev')
SHA ?= $(shell git rev-parse --short HEAD 2>/dev/null || echo dev)

##P PREFIX      - install prefix (default: '/usr/local')
PREFIX ?= /usr/local

##P DESTDIR     - staging directory prepended to every install path
DESTDIR ?=

# ------------------

BINDIR := $(DESTDIR)$(PREFIX)/bin
MANDIR := $(DESTDIR)$(PREFIX)/share/man/man1
BASHDIR := $(DESTDIR)$(PREFIX)/share/bash-completion/completions
ZSHDIR := $(DESTDIR)$(PREFIX)/share/zsh/site-functions
FISHDIR := $(DESTDIR)$(PREFIX)/share/fish/vendor_completions.d

.PHONY: all install docs clean help

### all - build the binary and generate the manpage (default)
all: main docs

### test - run unit tests
test: CFLAGS = $(COMMON_CFLAGS) $(DEBUG_CFLAGS) -DTEST=1
test: LDFLAGS = $(SANITIZERS)
src/spawn: src/log.o
test: clean src/spawn
	@src/spawn

### install - install the executable, the manpage and the completions
install:
	@if [ ! -f main ]; then \
		echo "ERROR: missing binary. Run 'make all' first."; \
		exit 1; \
	fi
	@echo "Installing dewrun..."
	@install -Dm755 main ${BINDIR}/dewrun
	@echo "  Executable : ${BINDIR}/dewrun"
	@if [ -f dewrun.1.roff ]; then \
		install -Dm644 dewrun.1.roff ${MANDIR}/dewrun.1; \
		echo "  Man        : ${MANDIR}/dewrun.1"; \
	fi
	@# install -Dm644 completions/dewrun.bash ${BASHDIR}/dewrun
	@# install -Dm644 completions/dewrun.zsh ${ZSHDIR}/_dewrun
	@# install -Dm644 completions/dewrun.fish ${FISHDIR}/dewrun.fish
	@# echo "  Completions: ${BASHDIR}, ${ZSHDIR}, ${FISHDIR}"
	@echo "Installing dewrun... DONE"

### docs - generate the manpage from the scdoc template
docs:
	@if command -v scdoc > /dev/null 2>&1; then \
		echo "Generating manpage dewrun.1.roff..."; \
		sed "s/##VERSION##/${VERSION}/g; s/##SHA##/${SHA}/g" dewrun.1.scd.tpl > dewrun.1.scd; \
		scdoc < dewrun.1.scd > dewrun.1.roff; \
		echo "Generating manpage dewrun.1.roff... DONE"; \
	else \
		echo "WARN: Unable to find scdoc. Skipping manpage generation."; \
	fi

### help - list available targets
help:
	@echo "Usage: make [parameters] [target]"
	@echo
	@echo "Parameters:"
	@grep -e '^##P ' $(MAKEFILE_LIST) | sed 's/^##P /  /'
	@echo
	@echo "Targets:"
	@grep -e '^### ' $(MAKEFILE_LIST) | sed 's/^### /  /'

### clean - remove build artifacts
clean:
	rm -f main *.o src/*.o protocols/*.c protocols/*.h src/spawn

### watch - watch source folder and rebuild
watch: clean
	@while inotifywait -r -e modify .; do make BUILD_TYPE=debug; done

### watch-test - watch source folder and run tests
watch-test: clean
	@while inotifywait -r -e modify .; do make test; done

# ---------------------

protocols/xdg-shell-protocol.h:
	wayland-scanner client-header \
		./protocols/xdg-shell.xml $@

protocols/xdg-shell-protocol.c: protocols/xdg-shell-protocol.h
	wayland-scanner private-code \
		./protocols/xdg-shell.xml $@

protocols/xdg-shell-protocol.o: CFLAGS := -O2 $(DISTRO_CFLAGS)
protocols/xdg-shell-protocol.o: protocols/xdg-shell-protocol.h \
	protocols/xdg-shell-protocol.c

protocols/wlr-layer-shell-unstable-v1.h: protocols/xdg-shell-protocol.o
	wayland-scanner client-header \
		./protocols/wlr-layer-shell-unstable-v1.xml $@

protocols/wlr-layer-shell-unstable-v1.c: protocols/wlr-layer-shell-unstable-v1.h
	wayland-scanner private-code \
		./protocols/wlr-layer-shell-unstable-v1.xml $@

protocols/wlr-layer-shell-unstable-v1.o: CFLAGS := -O2 $(DISTRO_CFLAGS)
protocols/wlr-layer-shell-unstable-v1.o: protocols/wlr-layer-shell-unstable-v1.h \
	protocols/wlr-layer-shell-unstable-v1.c

main.o: protocols/wlr-layer-shell-unstable-v1.h
src/ui.o: src/ctx.o src/log.o
src/ctx.o: src/log.o
src/shell.o: src/log.o src/ctx.o src/timer.o \
	protocols/wlr-layer-shell-unstable-v1.h
src/config.o: src/log.o
src/run.o: src/log.o
src/bang.o: src/log.o
src/spawn.o: src/log.o

main: CFLAGS += $(DEPS_CFLAGS) \
	-isystem . -DVERSION='"$(VERSION)"' -DSHA='"$(SHA)"'
main: LDLIBS += $(DEPS_LIBS)
main: main.o protocols/wlr-layer-shell-unstable-v1.o \
	protocols/xdg-shell-protocol.o src/log.o src/ctx.o src/shell.o src/timer.o \
	src/ui.o src/cli.o src/config.o src/fuzzy.o src/spawn.o src/bang.o src/run.o \
	src/hashset.o
	$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@
