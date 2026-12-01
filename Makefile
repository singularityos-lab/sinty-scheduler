FOUNDATION ?= foundationc-selfhost
PKG_CONFIG ?= pkg-config
PREFIX ?= /usr/local
BUILD_DIR ?= build

daemon = cmd/sinty-schedd
package = $(daemon)/foundation
archive = $(BUILD_DIR)/libsinty_scheduler.a
header = $(BUILD_DIR)/sinty_scheduler.h
runtime_header = $(BUILD_DIR)/foundation/library.h
gio_cflags = $(shell $(PKG_CONFIG) --cflags gio-2.0)
gio_libs = $(shell $(PKG_CONFIG) --libs gio-2.0)

.PHONY: all lint test install clean

all: $(BUILD_DIR)/sinty-schedd

$(BUILD_DIR):
	mkdir -p $@

$(archive) $(header) $(runtime_header) &: $(package)/foundation.package $(package)/foundation.lock \
		$(wildcard $(package)/src/*.fn $(package)/native/*.c) \
		$(daemon)/build-foundation.sh $(daemon)/foundation-cc.sh | $(BUILD_DIR)
	FOUNDATION_C_COMPILER="$(CC)" FOUNDATION_ARCHIVER="$(AR)" PKG_CONFIG="$(PKG_CONFIG)" \
		SINTY_SCHEDULER_CFLAGS="$(CPPFLAGS) $(CFLAGS)" \
		sh $(daemon)/build-foundation.sh "$(FOUNDATION)" $(package) $(archive)

$(BUILD_DIR)/sinty-schedd: $(daemon)/main.c $(archive) $(header) $(runtime_header)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I$(BUILD_DIR) $(LDFLAGS) -o $@ $< $(archive) $(gio_libs) $(LDLIBS)

$(BUILD_DIR)/daemon-test: tests/daemon.c $(archive) $(header) $(runtime_header)
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $(gio_cflags) -I$(BUILD_DIR) $(LDFLAGS) \
		-o $@ $< $(archive) $(gio_libs) $(LDLIBS)

lint:
	"$(FOUNDATION)" lint "$(abspath $(package))"

test: lint $(BUILD_DIR)/daemon-test
	$(BUILD_DIR)/daemon-test

install: all
	install -D -m 0755 $(BUILD_DIR)/sinty-schedd "$(DESTDIR)$(PREFIX)/libexec/sinty-schedd"
	install -D -m 0644 data/dev.sinty.Scheduler.conf "$(DESTDIR)$(PREFIX)/share/dbus-1/system.d/dev.sinty.Scheduler.conf"
	install -D -m 0644 data/dev.sinty.Scheduler.service "$(DESTDIR)$(PREFIX)/share/dbus-1/system-services/dev.sinty.Scheduler.service"
	install -D -m 0644 data/dev.sinty.scheduler.policy "$(DESTDIR)$(PREFIX)/share/polkit-1/actions/dev.sinty.scheduler.policy"
	install -D -m 0644 data/fsync-heavy.conf "$(DESTDIR)$(PREFIX)/share/sinty-scheduler/fsync-heavy.conf"
	install -D -m 0644 data/sinty-schedd.service "$(DESTDIR)$(PREFIX)/lib/systemd/system/sinty-schedd.service"

clean:
	rm -f $(archive) $(header) $(runtime_header) $(BUILD_DIR)/sinty-schedd $(BUILD_DIR)/daemon-test
