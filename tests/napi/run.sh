#!/bin/sh
# Builds the Node-API test addons and runs their tests.
# Usage: tests/napi/run.sh [path/to/qjs [outdir]] [-- test_dir...]
set -eu

srcdir=$(cd "$(dirname "$0")" && pwd)
qjs=${1:-$srcdir/../../build/qjs}
qjs=$(cd "$(dirname "$qjs")" && pwd)/$(basename "$qjs")
outdir=${2:-$(dirname "$qjs")/napi}
CC=${CC:-cc}
CXX=${CXX:-c++}
CFLAGS="-I$srcdir/../.. -Wall -Wextra -Wno-unused-parameter -shared -fPIC"
case $(uname -s) in
    Darwin) CFLAGS="$CFLAGS -undefined dynamic_lookup";;
esac

shift $(($# > 2 ? 2 : $#))
[ "${1:-}" = "--" ] && shift
if [ $# -eq 0 ]; then
    set -- $(cd "$srcdir" && ls -d */ | tr -d /)
fi

# compile SRC... into OUT.so, as C++ if any source is C++
compile() {
    out=$1; shift
    cc=$CC
    for f; do case $f in *.cc) cc=$CXX;; esac; done
    $cc $CFLAGS -o "$out" "$@"
}

failed=0
for t; do
    src=$srcdir/$t
    out=$outdir/$t
    mkdir -p "$out"
    sources=$(cd "$src" && ls *.c *.cc 2>/dev/null) || true
    if grep -q 'binding\.\${ext}' "$src"/test*.js; then
        # all sources make up one addon
        (cd "$src" && compile "$out/binding.so" $sources) ||
            { failed=1; continue; }
    else
        # every source is an addon of its own
        for f in $sources; do
            (cd "$src" && compile "$out/${f%.*}.so" "$f") || failed=1
        done
    fi
    for js in "$src"/test*.js; do
        name=$t/$(basename "$js")
        if (cd "$out" &&
            "$qjs" --napi --std -I "$srcdir/polyfill.js" "$js"); then
            echo "PASS $name"
        else
            echo "FAIL $name"
            failed=1
        fi
    done
done
exit $failed
