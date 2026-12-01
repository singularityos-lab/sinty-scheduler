FOUNDATION ?= foundationc-selfhost
FOUNDATION_STAGE0 ?= foundationc
FOUNDATION_BUILD ?= foundation
PKG_CONFIG ?= pkg-config
PREFIX ?= /usr/local
BUILD_DIR ?= build

daemon = cmd/sinty-schedd
package = $(daemon)/foundation
wire = $(daemon)/wire
archive = $(BUILD_DIR)/libsinty_scheduler.a
header = $(BUILD_DIR)/sinty_scheduler.h
runtime_header = $(BUILD_DIR)/foundation/library.h
glib_cflags = $(shell $(PKG_CONFIG) --cflags glib-2.0)
glib_libs = $(shell $(PKG_CONFIG) --libs glib-2.0)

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

$(BUILD_DIR)/sinty-schedd: $(wire)/foundation.package $(wire)/foundation.lock \
		$(wildcard $(wire)/src/*.fn) $(daemon)/build-wire.sh $(archive)
	CC="$(CC)" CPPFLAGS="$(CPPFLAGS)" CFLAGS="$(CFLAGS)" LDFLAGS="$(LDFLAGS)" \
		LDLIBS="$(LDLIBS)" PKG_CONFIG="$(PKG_CONFIG)" \
		sh $(daemon)/build-wire.sh "$(FOUNDATION_BUILD)" "$(FOUNDATION_STAGE0)" \
			$(wire) $(archive) $@

$(BUILD_DIR)/daemon-test: tests/daemon.c $(archive) $(header) $(runtime_header)
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $(glib_cflags) -I$(BUILD_DIR) $(LDFLAGS) \
		-o $@ $< $(archive) $(glib_libs) $(LDLIBS)

lint:
	"$(FOUNDATION)" lint "$(abspath $(package))"
	"$(FOUNDATION_BUILD)" check "$(abspath $(wire))" --compiler "$(FOUNDATION_STAGE0)"
	"$(FOUNDATION_STAGE0)" lint "$(abspath $(wire))"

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
