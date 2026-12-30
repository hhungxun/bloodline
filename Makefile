BLOOD ?= $(HOME)/.blood/bin/blood

.PHONY: all check lint test build install clean

all: check lint test build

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

install: build
	install -Dm755 bloodline $(DESTDIR)/usr/local/bin/bloodline
	install -Dm755 blctl $(DESTDIR)/usr/local/bin/blctl
	install -Dm755 bloodline-launcher $(DESTDIR)/usr/local/bin/bloodline-launcher
	install -Dm755 bloodline-files $(DESTDIR)/usr/local/bin/bloodline-files
	install -Dm755 bloodline-bar $(DESTDIR)/usr/local/bin/bloodline-bar
	install -Dm644 packaging/bloodline.desktop $(DESTDIR)/usr/share/wayland-sessions/bloodline.desktop
	install -Dm644 bloodline.conf $(DESTDIR)/usr/share/bloodline/bloodline.conf

clean:
	rm -f bloodline blctl bloodline-launcher bloodline-files bloodline-bar
