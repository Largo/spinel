#!/bin/bash
# tools/cs-bench.sh [bench...]: run Spinel benchmarks through the C# back end
# and sort each into EMIT (refused by --emit-cs), BUILD (the C# did not
# compile), DIFF (wrong output), PASS. Logs under $OUT (default /tmp/cs-bench).
here=$(cd "$(dirname "$0")/.." && pwd)
export here OUT=${OUT:-/tmp/cs-bench}; mkdir -p "$OUT"
one() {
  b=$1; f=$here/benchmark/$b.rb; d=$OUT/$b; mkdir -p "$d"
  if ! "$here/bin/spinel" --emit-cs "$f" -o "$d/$b.cs" >"$d/emit.log" 2>&1; then echo "EMIT  $b"; return; fi
  if ! SPINEL_CS_BUILD=$OUT/proj "$here/tools/spinel-cs" "$f" -o "$d/run" >"$d/build.log" 2>&1; then echo "BUILD $b"; return; fi
  ( cd "$here/benchmark" && timeout 120 "$d/run" > "$d/out.txt" 2>"$d/err.txt" )
  if cmp -s "$d/out.txt" "$f.expected"; then echo "PASS  $b"; else echo "DIFF  $b"; fi
}
export -f one
[ $# -eq 0 ] && set -- $(cd "$here/benchmark" && ls bm_*.rb | sed 's/\.rb$//')
printf '%s\n' "$@" | xargs -P "${JOBS:-6}" -I{} bash -c 'one {}' | sort
