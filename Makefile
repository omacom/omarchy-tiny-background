# Builds omarchy-tiny-background: one C file and the Wayland protocols it speaks.
PREFIX ?= /usr
CFLAGS ?= -Os
PROTOCOLS_DIR := $(shell pkg-config --variable=pkgdatadir wayland-protocols)
# xdg-shell only because layer-shell's popup request names xdg_popup.
PROTOCOLS := protocols/wlr-layer-shell-unstable-v1.xml \
	$(PROTOCOLS_DIR)/stable/viewporter/viewporter.xml \
	$(PROTOCOLS_DIR)/stable/xdg-shell/xdg-shell.xml
GENERATED := $(foreach p,$(PROTOCOLS),build/$(basename $(notdir $(p)))-client-protocol.h build/$(basename $(notdir $(p)))-protocol.c)

omarchy-tiny-background: omarchy-tiny-background.c $(GENERATED)
	$(CC) $(CFLAGS) $(CPPFLAGS) -Wall -Ibuild -o $@ $< build/*-protocol.c $(LDFLAGS) $(shell pkg-config --cflags --libs wayland-client)

build/%-client-protocol.h:
	@mkdir -p build
	wayland-scanner client-header $(filter %/$*.xml,$(PROTOCOLS)) $@

build/%-protocol.c:
	@mkdir -p build
	wayland-scanner private-code $(filter %/$*.xml,$(PROTOCOLS)) $@

install: omarchy-tiny-background
	install -Dm755 omarchy-tiny-background $(DESTDIR)$(PREFIX)/bin/omarchy-tiny-background

clean:
	rm -rf build omarchy-tiny-background

.PHONY: install clean
