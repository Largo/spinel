#!/bin/bash
# tools/cs-perf.sh [bench...]: wall-clock seconds for CRuby, Spinel's C output,
# the C# output on the .NET JIT, and the C# output as a NativeAOT binary.
# One run each, sequential (no timing overlap). CSV on stdout.
here=$(cd "$(dirname "$0")/.." && pwd)
OUT=${OUT:-/tmp/cs-perf}; mkdir -p "$OUT"
T=${TIMEOUT:-120}
secs() { local s e; s=$(date +%s.%N); ( cd "$here/benchmark" && timeout "$T" "$@" > "$OUT/last.out" 2>/dev/null ); local rc=$?; e=$(date +%s.%N)
  if [ $rc -eq 124 ]; then echo "timeout"; elif [ $rc -ne 0 ]; then echo "fail"; else echo "$e - $s" | bc | xargs printf '%.3f'; fi; }
ok() { cmp -s "$OUT/last.out" "$here/benchmark/$1.rb.expected" && echo "" || echo "!"; }
[ $# -eq 0 ] && set -- $(cd "$here/benchmark" && ls bm_*.rb | sed 's/\.rb$//')
echo "bench,cruby,spinel_c,dotnet_jit,dotnet_aot"
for b in "$@"; do
  f=$here/benchmark/$b.rb
  r=$(secs ruby "$f")
  c="-"; if "$here/spinel" "$f" -o "$OUT/$b.c.bin" >/dev/null 2>&1; then c=$(secs "$OUT/$b.c.bin")$(ok $b); fi
  j="-"; if SPINEL_CS_BUILD=$OUT/proj "$here/tools/spinel-cs" "$f" -o "$OUT/$b.jit" >/dev/null 2>&1; then j=$(secs "$OUT/$b.jit")$(ok $b); fi
  a="-"; if SPINEL_CS_BUILD=$OUT/projaot "$here/tools/spinel-cs" "$f" --aot -o "$OUT/$b.aot" >/dev/null 2>&1; then a=$(secs "$OUT/$b.aot")$(ok $b); rm -rf "$OUT/projaot/$b/obj"; fi
  echo "$b,$r,$c,$j,$a"
done
