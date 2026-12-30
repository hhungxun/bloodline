BLOOD ?= $(HOME)/.blood/bin/blood
PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
DATADIR ?= $(PREFIX)/share
MANDIR ?= $(DATADIR)/man
SYSTEMD_USER_DIR ?= $(PREFIX)/lib/systemd/user

.PHONY: all check lint test build smoke site-check install uninstall clean

all: check lint test build site-check

check:
	$(BLOOD) check

lint:
	$(BLOOD) lint

test:
	$(BLOOD) test --engine vm --skip-tag native
	$(BLOOD) test

build:
	$(BLOOD) build bloodline.main -o bloodline
	$(BLOOD) build bloodline.ctl.main -o blctl
	$(BLOOD) build bloodline.launcher.main -o bloodline-launcher
	$(BLOOD) build bloodline.files.main -o bloodline-files
	$(BLOOD) build bloodline.bar.main -o bloodline-bar
	$(BLOOD) build bloodline.welcome.main -o bloodline-welcome

smoke: build
	@set -e; \
	export XDG_RUNTIME_DIR="$${XDG_RUNTIME_DIR:-/tmp/bloodline-ci-runtime}"; \
	mkdir -p "$$XDG_RUNTIME_DIR"; chmod 700 "$$XDG_RUNTIME_DIR"; \
	WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 ./bloodline >/tmp/bloodline_smoke.log 2>&1 & \
	WM_PID=$$!; \
	trap 'kill $$WM_PID 2>/dev/null || true' EXIT; \
	sleep 0.6; \
	SOCK="$$XDG_RUNTIME_DIR/bloodline/wayland-0.sock"; \
	BLOODLINE_SOCKET="$$SOCK" ./blctl ping; \
	BLOODLINE_SOCKET="$$SOCK" ./blctl dispatch workspace 3; \
	BLOODLINE_SOCKET="$$SOCK" ./bloodline-bar; \
	BLOODLINE_SOCKET="$$SOCK" ./blctl trace; \
	BLOODLINE_SOCKET="$$SOCK" ./blctl dispatch exit; \
	wait $$WM_PID; \
	trap - EXIT

site-check:
	@test -f site/index.html && test -f site/styles.css && test -f site/app.js && test -f site/logo.svg
	@! grep -q '\.\./assets/' site/index.html
	@sh -n packaging/bloodline-session

install: build
	install -Dm755 bloodline $(DESTDIR)$(BINDIR)/bloodline
	install -Dm755 packaging/bloodline-session $(DESTDIR)$(BINDIR)/bloodline-session
	install -Dm755 blctl $(DESTDIR)$(BINDIR)/blctl
	install -Dm755 bloodline-launcher $(DESTDIR)$(BINDIR)/bloodline-launcher
	install -Dm755 bloodline-files $(DESTDIR)$(BINDIR)/bloodline-files
	install -Dm755 bloodline-bar $(DESTDIR)$(BINDIR)/bloodline-bar
	install -Dm755 bloodline-welcome $(DESTDIR)$(BINDIR)/bloodline-welcome
	install -Dm644 packaging/bloodline.desktop $(DESTDIR)$(DATADIR)/wayland-sessions/bloodline.desktop
	install -Dm644 packaging/bloodline-portals.conf $(DESTDIR)$(DATADIR)/xdg-desktop-portal/bloodline-portals.conf
	install -Dm644 bloodline.conf $(DESTDIR)$(DATADIR)/bloodline/bloodline.conf
	install -Dm644 packaging/waybar/config.jsonc $(DESTDIR)$(DATADIR)/bloodline/waybar/config.jsonc
	install -Dm644 packaging/waybar/style.css $(DESTDIR)$(DATADIR)/bloodline/waybar/style.css
	install -Dm644 assets/logo.svg $(DESTDIR)$(DATADIR)/bloodline/waybar/logo.svg
	install -Dm644 packaging/systemd/bloodline.service $(DESTDIR)$(SYSTEMD_USER_DIR)/bloodline.service
	install -Dm644 packaging/systemd/bloodline-session.target $(DESTDIR)$(SYSTEMD_USER_DIR)/bloodline-session.target
	install -Dm644 docs/man/bloodline.1 $(DESTDIR)$(MANDIR)/man1/bloodline.1
	install -Dm644 docs/man/blctl.1 $(DESTDIR)$(MANDIR)/man1/blctl.1

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/bloodline \
	      $(DESTDIR)$(BINDIR)/bloodline-session \
	      $(DESTDIR)$(BINDIR)/blctl \
	      $(DESTDIR)$(BINDIR)/bloodline-launcher \
	      $(DESTDIR)$(BINDIR)/bloodline-files \
	      $(DESTDIR)$(BINDIR)/bloodline-bar \
	      $(DESTDIR)$(BINDIR)/bloodline-welcome \
	      $(DESTDIR)$(DATADIR)/wayland-sessions/bloodline.desktop \
	      $(DESTDIR)$(DATADIR)/xdg-desktop-portal/bloodline-portals.conf \
	      $(DESTDIR)$(DATADIR)/bloodline/bloodline.conf \
	      $(DESTDIR)$(DATADIR)/bloodline/waybar/config.jsonc \
	      $(DESTDIR)$(DATADIR)/bloodline/waybar/style.css \
	      $(DESTDIR)$(DATADIR)/bloodline/waybar/logo.svg \
	      $(DESTDIR)$(SYSTEMD_USER_DIR)/bloodline.service \
	      $(DESTDIR)$(SYSTEMD_USER_DIR)/bloodline-session.target \
	      $(DESTDIR)$(MANDIR)/man1/bloodline.1 \
	      $(DESTDIR)$(MANDIR)/man1/blctl.1

clean:
	rm -f bloodline blctl bloodline-launcher bloodline-files bloodline-bar bloodline-welcome
