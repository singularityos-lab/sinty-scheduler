#!/bin/sh
set -eu
compiler=$1
package=$(cd "$2" && pwd -P)
output=$3
directory=$(cd "$(dirname "$output")" && pwd -P)
work=$(mktemp -d "$directory/foundation.XXXXXX")
trap 'rm -rf "$work"' EXIT
script=$(cd "$(dirname "$0")" && pwd -P)
export SINTY_SCHEDULER_CC=${FOUNDATION_C_COMPILER:-cc}
export FOUNDATION_C_COMPILER=$script/foundation-cc.sh
TMPDIR=$work "$compiler" build-library "$package" -o "$work/sdk" --backend c --kind static --pic
mkdir -p "$directory/foundation"
cp "$work/sdk/include/foundation/library.h" "$directory/foundation/library.h"
mv "$work/sdk/include/sinty_scheduler.h" "$directory/sinty_scheduler.h"
mv "$work/sdk/lib/libsinty_scheduler.a" "$output"
