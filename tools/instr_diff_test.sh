#!/usr/bin/env bash
# Exercise tools/instr_diff.sh, the instruction-count gate.
#
#   tools/instr_diff_test.sh mock   stand-in compilers and a stand-in valgrind
#       whose numbers are fixed here, so the summary is known: what is
#       flagged, refused, skipped and accepted (test/tools_instr_diff.rb)
#   tools/instr_diff_test.sh live   $SPINEL against itself, which must pass,
#       and against a wrapper of it that compiles at -O 0, which must be
#       flagged unless a Perf-accept line names the program; under the real
#       valgrind, so it also holds the reading of its count (make
#       instr-diff-test; skipped where there is no valgrind)
set -eu
ROOT=$(pwd)
T=$(mktemp -d "${TMPDIR:-/tmp}/spinel-instr-diff-test.XXXXXX")
trap 'rm -rf "$T"' EXIT
cd "$T"

case "${1:-}" in
mock)
  # A stand-in compiler: `P -o OUT` writes a program that prints P.<side>.out
  # and then its arguments, writes P.<side>.alloc (if there is one) as its
  # allocation report and exits with P.<side>.rc (else 0), and leaves the
  # instructions of that program, P.<side>.instr, or P.<side>.wrap.instr
  # when it was given --int-overflow=wrap, beside it for the stand-in
  # valgrind. A program with a P.pid prints its process id too, another
  # one each run, one with a P.<side>.err prints that to standard error, and
  # one with a P.<side>.refuse does not compile. <side> is the name the
  # stand-in is invoked by.
  mock() {
    cat > "$T/$1" <<'MOCK'
#!/usr/bin/env bash
side=$(basename "$0"); prog=; out=; mode=
while [ "$#" -gt 0 ]; do
  case "$1" in -o) out=$2; shift;; --int-overflow=wrap) mode=.wrap;; *.rb) prog=$1;; esac
  shift
done
[ -f "$prog.$side.refuse" ] && { echo "spinel: $prog: refused" >&2; exit 1; }
rc=0; [ -f "$prog.$side.rc" ] && rc=$(cat "$prog.$side.rc")
pid=; [ -f "$prog.pid" ] && pid='echo $$'
[ -f "$prog.$side.err" ] && pid="cat '$PWD/$prog.$side.err' >&2"
printf '#!/bin/sh\ncat "%s"\n[ $# -gt 0 ] && echo "args: $*"\n%s\n[ -n "$SPINEL_ALLOC_REPORT" ] && [ -f "%s" ] && cp "%s" "$SPINEL_ALLOC_REPORT"\nexit %s\n' \
  "$PWD/$prog.$side.out" "$pid" "$PWD/$prog.$side.alloc" "$PWD/$prog.$side.alloc" "$rc" > "$out"
chmod +x "$out"
cp "$prog.$side$mode.instr" "$out.instr"
MOCK
    chmod +x "$T/$1"
  }
  mock ref
  mock new
  # The stand-in valgrind: runs the program and writes the count the
  # compiler left beside it the way cachegrind writes its own, with a
  # million more for each argument the new side's program is given.
  mkdir bin
  cat > bin/valgrind <<'MOCK'
#!/usr/bin/env bash
log=
while [ "$#" -gt 0 ]; do
  case "$1" in --log-file=*) log=${1#--log-file=};; --*) ;; *) break;; esac
  shift
done
n=$(cat "$1.instr")
case $1 in *.new) n=$((n + ($# - 1) * 1000000));; esac
printf '==7== \n==7== I refs:        %s\n' "$(echo "$n" | sed -e :a -e 's/\(.*[0-9]\)\([0-9]\{3\}\)/\1,\2/;ta')" > "$log"
exec "$@"
MOCK
  chmod +x bin/valgrind
  PATH=$T/bin:$PATH

  # same.rb does not move and noise.rb moves by less than the threshold;
  # slower.rb rises past it and faster.rb falls; small.rb rises by half,
  # which is fewer instructions than the floor; allocs.rb executes the same
  # and allocates far more; noreport.rb writes no allocation report; args.rb
  # gets the two words of its .args in the counted run; raises.rb exits 1 on both sides and is
  # compared; quiet.rb prints differently and exits.rb exits 1 only on the
  # new side, which are refused, as lost.rb is, which only the reference
  # compiles; added.rb only the new compiler compiles, pid.rb prints
  # another number each run and clock.rb reads the clock, which are
  # skipped; d/e.rb and d_e.rb differ only in a slash
  mkdir d
  for p in same noise slower faster small allocs noreport args raises quiet exits lost added pid clock d/e d_e; do
    printf 'p 1\n' > $p.rb
    for side in ref new; do printf 'out\n' > $p.rb.$side.out
      printf '250000000\n' > $p.rb.$side.instr
      printf 'alloc;String 10\nalloc;Holder 2\n# bytes String 1000\n# bytes Holder 32\n' > $p.rb.$side.alloc; done
  done
  printf '251000000\n' > noise.rb.new.instr
  printf '262500000\n' > slower.rb.new.instr
  printf '200000000\n' > faster.rb.new.instr
  printf '100000\n' > small.rb.ref.instr; printf '150000\n' > small.rb.new.instr
  printf 'alloc;String 2010\nalloc;Holder 2\n# bytes String 2001000\n# bytes Holder 32\n' > allocs.rb.new.alloc
  rm noreport.rb.ref.alloc noreport.rb.new.alloc
  printf '1000000 200\n' > args.rb.args
  printf '1\n' > raises.rb.ref.rc; printf '1\n' > raises.rb.new.rc
  printf 'other\n' > quiet.rb.new.out
  printf '1\n' > exits.rb.new.rc
  : > lost.rb.new.refuse; : > added.rb.ref.refuse; : > pid.rb.pid
  printf 'p Time.now\n' > clock.rb
  printf '300000000\n' > d_e.rb.new.instr
  all="same.rb noise.rb slower.rb faster.rb small.rb allocs.rb noreport.rb args.rb raises.rb quiet.rb exits.rb lost.rb added.rb pid.rb clock.rb d/e.rb d_e.rb"
  run() { status=0; "$@" || status=$?; echo "instr_diff exit $status"; }
  run bash "$ROOT/tools/instr_diff.sh" ./ref ./new $all

  # The same pairs with what the commits accept: slower.rb by its path,
  # quiet.rb by its name without .rb in an indented message, as git log
  # shows one; allocs.rb is named without a reason, which accepts nothing,
  # and same.rb needs no accepting
  cat > messages <<'EOF'
Check the index of a slice

Perf-accept: slower.rb the bounds check is the fix; 5% on this loop
    Perf-accept: quiet the old answer was wrong
Perf-accept: allocs.rb
Perf-accept: same.rb not needed
EOF
  INSTR_DIFF_ACCEPT=messages run bash "$ROOT/tools/instr_diff.sh" ./ref ./new slower.rb quiet.rb allocs.rb same.rb
  # every flagged program accepted: the gate passes
  INSTR_DIFF_ACCEPT=messages run bash "$ROOT/tools/instr_diff.sh" ./ref ./new slower.rb quiet.rb same.rb

  # Flags reach both compilers: in the wrap mode the new side of mode.rb is
  # slower, in the default mode it is not. A tighter threshold flags
  # noise.rb, and its `fps:` line, which differs, is not compared when told
  printf 'p 1\n' > mode.rb
  for side in ref new; do printf 'out\n' > mode.rb.$side.out; printf '250000000\n' > mode.rb.$side.instr; done
  printf '240000000\n' > mode.rb.ref.wrap.instr; printf '260000000\n' > mode.rb.new.wrap.instr
  INSTR_DIFF_FLAGS=--int-overflow=wrap run bash "$ROOT/tools/instr_diff.sh" ./ref ./new mode.rb
  printf 'fps: 1460.2\nchecksum: 59662\n' > noise.rb.ref.out; printf 'fps: 1071.9\nchecksum: 59662\n' > noise.rb.new.out
  INSTR_DIFF_PCT=0.3 INSTR_DIFF_IGNORE='^fps: ' run bash "$ROOT/tools/instr_diff.sh" ./ref ./new noise.rb mode.rb

  # Two programs that die alike on standard output and by their status, of
  # different errors, are different programs
  printf 'p 1\n' > dies.rb
  for side in ref new; do : > dies.rb.$side.out; printf '1\n' > dies.rb.$side.rc; printf '250000000\n' > dies.rb.$side.instr; done
  printf 'dies.rb:1: divided by 0 (ZeroDivisionError)\n' > dies.rb.ref.err; printf 'dies.rb:1: wrong (ArgumentError)\n' > dies.rb.new.err
  run bash "$ROOT/tools/instr_diff.sh" ./ref ./new dies.rb

  # Nothing compared is no pass: every program skipped, or one that is not
  # there
  run bash "$ROOT/tools/instr_diff.sh" ./ref ./new clock.rb added.rb
  run bash "$ROOT/tools/instr_diff.sh" ./ref ./new same.rb gone.rb 2>&1

  # a job count xargs refuses and an accept file that is not there are
  # infrastructure errors
  INSTR_DIFF_JOBS=x run bash "$ROOT/tools/instr_diff.sh" ./ref ./new same.rb 2> /dev/null
  INSTR_DIFF_ACCEPT=nowhere run bash "$ROOT/tools/instr_diff.sh" ./ref ./new same.rb 2> /dev/null
  ;;
live)
  command -v valgrind > /dev/null || { echo "instr-diff-test: skipped (no valgrind)"; exit 0; }
  SPINEL=${SPINEL:-$ROOT/bin/spinel}
  case $SPINEL in /*) ;; *) SPINEL=$ROOT/$SPINEL;; esac
  # a loop the C compiler leaves alone at -O 0: several times the instructions
  cat > loop.rb <<'RUBY'
def mix(a, n)
  i = 0
  s = 0
  while i < n
    a[i % 64] = (a[(i + 1) % 64] * 31 + i) % 1000003
    s += a[i % 64]
    i += 1
  end
  s
end
puts mix(Array.new(64, 1), 300_000)
RUBY
  printf '#!/bin/sh\nexec "%s" -O 0 "$@"\n' "$SPINEL" > slow
  chmod +x slow
  fail() { echo "instr-diff-test: FAIL ($1)"; cat "$2"; exit 1; }
  status=0; bash "$ROOT/tools/instr_diff.sh" "$SPINEL" "$SPINEL" loop.rb > same.out 2>&1 || status=$?
  [ $status -eq 0 ] && grep -q '1 of 1 programs compared' same.out && grep -q 'loop\.rb .* +0\.0%' same.out ||
    fail "the compiler against itself: exit $status, expected 0 and no change" same.out
  status=0; bash "$ROOT/tools/instr_diff.sh" "$SPINEL" "$T/slow" loop.rb > slow.out 2>&1 || status=$?
  [ $status -eq 1 ] && grep -q '^  FAIL loop\.rb: instructions ' slow.out ||
    fail "the compiler against itself at -O 0: exit $status, expected 1 and loop.rb flagged" slow.out
  printf 'Perf-accept: loop.rb -O 0 is what this test asks for\n' > messages
  status=0; INSTR_DIFF_ACCEPT=messages bash "$ROOT/tools/instr_diff.sh" "$SPINEL" "$T/slow" loop.rb > accepted.out 2>&1 || status=$?
  [ $status -eq 0 ] && grep -q '^  accepted loop\.rb (instructions .*): -O 0 is what this test asks for$' accepted.out ||
    fail "the same with a Perf-accept line: exit $status, expected 0 and the line printed" accepted.out
  echo "instr-diff-test: pass ($(sed -n 's/^  FAIL loop\.rb: instructions \(.*\)$/-O 0: \1/p' slow.out))"
  ;;
*)
  sed -n '3,11p' "$ROOT/tools/instr_diff_test.sh" | sed 's/^# \{0,1\}//' >&2; exit 2
  ;;
esac
