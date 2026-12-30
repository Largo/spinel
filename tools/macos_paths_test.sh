#!/usr/bin/env bash
# macos_paths_test.sh -- run some programs on the code that only macOS uses.
#
# macOS keeps the thread's state in one variable (sp_types.h, SP_TLS_GROUP)
# and gives a block of 32 KB or more a mapping of its own (sp_gc.h,
# SP_BIG_MAP_MIN). A change elsewhere that such a block, or a member that is
# missing in that variable, does not fit was seen on a macOS machine alone,
# days later. -DSP_MACOS_PATHS builds both here: `make macos-paths-test`
# compiles the threaded runtime with it into build/macos-paths, and this
# script the programs below against that archive, and compares what they
# print with what `make test` expects of them.
#
#   SPINEL=bin/spinel CC=cc CFLAGS=... LIB=build/macos-paths/libspinel_rt_mt.a tools/macos_paths_test.sh [file.rb ...]
#
# The C of a package that a program needs is compiled here too: the objects
# beside it are built for the runtime of this system.
set -u
cd "$(dirname "$0")/.." || exit 2
: "${SPINEL:=bin/spinel}" "${CC:=cc}" "${CFLAGS:=-O1}" "${LDFLAGS:=}" "${TIMEOUT:=}"
: "${LIB:=build/macos-paths/libspinel_rt_mt.a}"
[ $# -gt 0 ] || set -- test/large_object_block.rb test/string_large_payload_lifecycle.rb \
  test/thread_park_handler_depths.rb test/handler_stack_overflow.rb
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-macos-paths.XXXXXX") || exit 2
trap 'rm -rf "$tmp"' EXIT
ok=1
fail() { echo "macos-paths-test: FAIL ($1)"; [ -s "$2" ] && head -n 6 "$2"; ok=0; }
for t in "$@"; do
  n=$(basename "$t" .rb)
  "$SPINEL" "$t" -c --no-line-map -o "$tmp/$n.c" > "$tmp/$n.log" 2>&1 || { fail "$n: compile" "$tmp/$n.log"; continue; }
  pkgs=$("$SPINEL" "$t" --print-build -o "$tmp/$n" 2> /dev/null | sed -nE 's!^link .*/(packages/[^/]+)/([^/]+)\.o$!\1/\2.c!p' | sed 's/_mt\.c$/.c/')
  # shellcheck disable=SC2086
  $CC $CFLAGS -DSP_THREADS -DSP_MACOS_PATHS -Ilib -Ilib/regexp "$tmp/$n.c" $pkgs "$LIB" $LDFLAGS -lm -lpthread -o "$tmp/$n" > "$tmp/$n.log" 2>&1 ||
    { fail "$n: C compile" "$tmp/$n.log"; continue; }
  # as it is, with a collection at every step the allocator allows, and with
  # the heap frozen at each full collection (docs/internals/gc.md)
  for env in "" SPINEL_GC_STRESS=1 SPINEL_GC_FREEZE=1; do
    # shellcheck disable=SC2086
    env $env $TIMEOUT "$tmp/$n" > "$tmp/$n.out" 2> "$tmp/$n.err" < /dev/null
    rc=$?
    { diff "$t.expected" "$tmp/$n.out" > "$tmp/$n.diff" 2>&1 && [ $rc -eq 0 ]; } || { cat "$tmp/$n.err" >> "$tmp/$n.diff"; fail "$n${env:+, $env}: exit $rc" "$tmp/$n.diff"; }
  done
done
[ $ok -eq 1 ] || exit 1
echo "macos-paths-test: pass"
