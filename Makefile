# Simple install without installer/install.sh: build in place and link the command.
#
# The shell runs from ~/.config/end4pC/build (the compositor configs point
# there and meson.build sets install:false), so "install" here means:
#   meson setup (release+LTO) + ninja, symlink ~/.local/bin/end4pC,
#   and the application-menu entries for the separate programs.
# It does NOT install distro packages, dotfiles or compositor configs,
# and never touches your settings - for the full first-time setup
# (packages, dotfiles, compositor configs, palette) use installer/install.sh.
#
#   make                                  build (same as `make build`)
#   make install                          build + link ~/.local/bin/end4pC + menu entries
#   make install APPS=play3r,fil3s        only those programs (APPS=none / APPS=all)
#   make uninstall                        remove the symlink and menu entries (keeps build/ and settings)
#   make clean                            delete build/

BUILD := build
ALL_APPS := play3r,fil3s,t3xt,imag3s,calculat3,part3d,view3r,vid3os,softwar3

# APPS unset keeps whatever an existing build chose; all/none/a list set it.
ifeq ($(APPS),all)
APPS_OPT := -Dapps=$(ALL_APPS)
else ifeq ($(APPS),none)
APPS_OPT := -Dapps=
else ifneq ($(APPS),)
APPS_OPT := -Dapps=$(APPS)
else
APPS_OPT :=
endif

.PHONY: all build install uninstall clean help

all: build

help:
	@printf '%s\n' \
		'make                    build' \
		'make install            build + link ~/.local/bin/end4pC + menu entries' \
		'make install APPS=...   only those programs (APPS=none / APPS=all)' \
		'make uninstall          remove the command and menu entries' \
		'make clean              delete build/'

build:
	@if [ -d "$(BUILD)/meson-private" ]; then \
		meson setup --reconfigure "$(BUILD)" -Dbuildtype=release -Db_lto=true $(APPS_OPT) >/dev/null; \
	else \
		meson setup "$(BUILD)" -Dbuildtype=release -Db_lto=true $(APPS_OPT); \
	fi
	ninja -C "$(BUILD)" $(if $(JOBS),-j$(JOBS))

install: build
	mkdir -p "$(HOME)/.local/bin"
	ln -sfn "$(CURDIR)/$(BUILD)/end4pC" "$(HOME)/.local/bin/end4pC"
	./scripts/install-desktop-entries.sh
	@echo "installed: end4pC -> $(CURDIR)/$(BUILD)/end4pC"
	@echo "next: make sure your compositor config starts the shell (docs/install.md), ~/.local/bin is in PATH, then: end4pC restart"

uninstall:
	rm -f "$(HOME)/.local/bin/end4pC"
	rm -f "$${XDG_DATA_HOME:-$$HOME/.local/share}/applications"/end4pC-*.desktop
	@echo "removed the end4pC command and menu entries (build/ and settings kept)"

clean:
	rm -rf "$(BUILD)"
