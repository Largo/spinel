#!/bin/sh
# range_audit.sh -- do the ranges the compiler proved hold when the program runs?
#
#   tools/range_audit.sh [-j N] [-v] [-d DIR] FILE.rb...
#
# An Integer `+`, `-` or `*` with a proved range has no overflow check
# (src/analyze_range.c). This compiles each program that has such an operator
# with SP_RANGE_AUDIT, where each of them compares its operands and its result
# with the bounds it was compiled with, and runs it: a value outside ends the
# program with "sp: range claim broken". Then the operator would wrap in
# silence for some input, whatever this run printed.
#
# A program's output is not compared, nor its exit status: that is the
# corpus run's work. FILE.rb.args and FILE.rb.stdin are used when they are
# there. SPINEL names the compiler, CC the C compiler, SPINEL_FLAGS more
# flags, TIMEOUT a command that limits a run. Each of the N jobs works in
# DIR (build/range-audit) under its own number, over what the one before left.
#
# -v prints a line for every program. Exit status: 0 no bound was broken, 1
# one was, 2 a usage error, or a program that does not build with the audit.
# `make range-audit` runs it on a few programs, RANGE_AUDIT_FILES on others:
#
#   make range-audit RANGE_AUDIT_FILES="$(echo test/*.rb)" RANGE_AUDIT_JOBS=4
usage() { echo "usage: tools/range_audit.sh [-j N] [-v] [-d DIR] FILE.rb..." >&2; exit 2; }
jobs=1; verbose=; dir=build/range-audit
while getopts j:vd: o; do
  case $o in
    j) jobs=$OPTARG ;;
    v) verbose=1 ;;
    d) dir=$OPTARG ;;
    *) usage ;;
  esac
done
shift $((OPTIND - 1))
[ $# -gt 0 ] && [ "$jobs" -gt 0 ] 2>/dev/null || usage
SPINEL=${SPINEL:-bin/spinel}; CC=${CC:-cc}
mkdir -p "$dir" || exit 2

# one FILE.rb: its line of the count goes to fd 3
audit() {
  f=$1; p=$2
  if ! $SPINEL $SPINEL_FLAGS "$f" -c --force --no-line-map -o "$p.c" >"$p.log" 2>&1; then echo none >&3; return; fi
  n=$(grep -oE 'sp_int_rg(_kept)?\(' "$p.c" | wc -l | tr -d ' ')
  if [ "$n" = 0 ]; then echo none >&3; [ -z "$verbose" ] || echo "$f: none"; return; fi
  if ! $SPINEL $SPINEL_FLAGS "--cc=$CC -DSP_RANGE_AUDIT" "$f" -o "$p.bin" >"$p.log" 2>&1; then
    echo "range-audit: $f does not build with the audit"; sed -n 1,3p "$p.log"; echo nobuild >&3; return
  fi
  args=; [ ! -f "$f.args" ] || args=$(cat "$f.args")
  in=/dev/null; [ ! -f "$f.stdin" ] || in=$f.stdin
  $TIMEOUT "$p.bin" $args <"$in" >"$p.out" 2>"$p.err"
  if grep -h 'range claim broken' "$p.err" "$p.out" >"$p.log" 2>/dev/null; then
    echo "range-audit: $f: $(sed -n 1p "$p.log")"; echo broken >&3
  else
    echo "held $n" >&3; [ -z "$verbose" ] || echo "$f: $n operators"
  fi
}

j=0
while [ "$j" -lt "$jobs" ]; do
  ( i=0
    for f; do
      [ $((i % jobs)) != "$j" ] || audit "$f" "$dir/job$j"
      i=$((i + 1))
    done ) 3>"$dir/sum$j" &
  j=$((j + 1))
done
wait
j=0
while [ "$j" -lt "$jobs" ]; do cat "$dir/sum$j"; j=$((j + 1)); done | awk '
  { c[$1]++; if ($1 == "held") n += $2 }
  END {
    printf "range-audit: %d programs, %d with a proved operator (%d in all), %d with a broken bound, %d that do not build\n",
           NR, c["held"] + c["broken"] + c["nobuild"], n, c["broken"], c["nobuild"]
    exit c["broken"] ? 1 : c["nobuild"] ? 2 : 0
  }'
