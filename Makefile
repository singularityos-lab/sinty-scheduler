BIN := sinty-schedd
PREFIX ?= /usr/local
FOUNDATION ?= foundation
FOUNDATIONC ?= foundationc
OUT ?= build

.PHONY: all build test check install clean

all: build

build:
	cd $(BIN) && $(FOUNDATION) build . -o $(abspath $(OUT))/$(BIN)

test:
	$(FOUNDATION) test scheduler-core

check:
	$(FOUNDATIONC) format --check scheduler-core && $(FOUNDATIONC) lint scheduler-core
	$(FOUNDATIONC) format --check $(BIN) && $(FOUNDATIONC) lint $(BIN)

install: build
	install -D -m 0755 $(OUT)/$(BIN) "$(DESTDIR)$(PREFIX)/libexec/$(BIN)"
	install -D -m 0644 data/dev.sinty.Scheduler.conf "$(DESTDIR)$(PREFIX)/share/dbus-1/system.d/dev.sinty.Scheduler.conf"
	install -D -m 0644 data/dev.sinty.Scheduler.service "$(DESTDIR)$(PREFIX)/share/dbus-1/system-services/dev.sinty.Scheduler.service"
	install -D -m 0644 data/dev.sinty.scheduler.policy "$(DESTDIR)$(PREFIX)/share/polkit-1/actions/dev.sinty.scheduler.policy"
	install -D -m 0644 data/fsync-heavy.conf "$(DESTDIR)$(PREFIX)/share/sinty-scheduler/fsync-heavy.conf"
	install -D -m 0644 data/sinty-schedd.service "$(DESTDIR)$(PREFIX)/lib/systemd/system/sinty-schedd.service"

clean:
	rm -rf $(OUT)
