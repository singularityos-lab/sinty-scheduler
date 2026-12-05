#!/bin/sh
set -eu

build=$1
compiler=$2
project=$(cd "$3" && pwd -P)
core=$4
output=$5
sdk=${FOUNDATION_SDK_ROOT:-}
if [ -z "$sdk" ]; then
    compiler_path=$(readlink -f "$(command -v "$compiler")")
    sdk=$(cd "$(dirname "$compiler_path")/.." && pwd -P)
fi
runtime=$sdk/runtime
work=$(mktemp -d "$(dirname "$output")/wire.XXXXXX")
trap 'rm -rf "$work"' EXIT

"$build" check "$project" --compiler "$compiler"
"$compiler" emit-c "$project" -o "$work/program.c"

set -- "$work/program.c"
for source in "$runtime"/src/*.c; do
    case "$source" in
        */core_print.c|*_windows.c|*wamr*) ;;
        *) set -- "$@" "$source" ;;
    esac
done

set -f
for digest in $(sed -n 's/^package [^ ]* [^ ]* sha256:\([0-9a-f]*\) registry .*/\1/p' "$project/foundation.lock"); do
    package=
    for cache in ${FOUNDATION_PACKAGE_CACHE:-} "$HOME/.cache/foundation/store" "$HOME/.cache/foundation/packages"; do
        if [ -f "$cache/sha256/$digest/foundation.package" ]; then
            package=$cache/sha256/$digest
            break
        fi
    done
    [ -n "$package" ] || { echo "package $digest is not in the cache" >&2; exit 1; }
    for source in $(sed -n 's/^native_source \([^ ]*\)\( target linux\)\{0,1\}$/\1/p' "$package/foundation.package"); do
        set -- "$@" "$package/$source"
    done
done

libs=$("${PKG_CONFIG:-pkg-config}" --libs glib-2.0)
"${CC:-cc}" ${CPPFLAGS:-} ${CFLAGS:--O2} -I"$runtime/include" -I"$runtime/src" \
    "$@" "$core" ${LDFLAGS:-} $libs ${LDLIBS:-} -lpthread -lm -ldl -o "$work/sinty-schedd"
mv "$work/sinty-schedd" "$output"
