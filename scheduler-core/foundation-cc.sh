#!/bin/sh
set -eu
set -f
flags=$("${PKG_CONFIG:-pkg-config}" --cflags glib-2.0)
exec "${SINTY_SCHEDULER_CC:-cc}" $flags ${SINTY_SCHEDULER_CFLAGS:-} "$@"
