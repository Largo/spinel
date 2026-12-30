#!/usr/bin/env bash
# instr_diff.sh -- run the same programs built by two compilers and compare
# the instructions each executes.
#
#   tools/instr_diff.sh REF_SPINEL NEW_SPINEL PROGS...
#
# tools/alloc_diff.sh measures what a change allocates; this measures what
# it executes, and it is a verdict where that one is a report. Each program
# is built by both compilers through the driver (`spinel PROG -o BIN`), so
# the link-time optimization and the C flags are the ones a user gets, and
# each binary is run twice: once plainly under SPINEL_ALLOC_REPORT, for its
# output, its exit status and its allocation totals, and once under
# valgrind, for the number of instructions it executes. A program whose
# instructions rose past the threshold is flagged, and so is one whose
# allocations or allocated bytes did; either makes the exit status 1.
#
# Instructions and not seconds: on a shared machine the wall time of the
# same binary swings by 5 to 20%, so a few percent cannot be told from the
# weather. Measured on 2026-12-30 (x86-64, gcc 13, valgrind 3.22, three
# other builds running on the same four cores), optcarrot in both Integer
# modes and five benchmarks:
#
#   the same binary, five runs      at most 1,131 instructions apart
#                                   (0.00002% of the count)
#   the same source built twice     byte-identical binaries, the same counts
#
# The floor is the run itself, a few hundred instructions that follow the
# clock (a `fps:` line, the pace of the collector's trim), not the size of
# the program. The threshold is therefore not a noise margin: 1% and 100,000
# instructions is where a rise is taken to be a cost and not a different
# start-up or a moved branch. A count is only comparable with another one
# taken on the same machine by the same valgrind, C compiler and libc,
# which is why both sides are built and run here and no number is kept.
#
# A count is not a time: a change can execute fewer instructions and run no
# faster (cache misses, mispredicted branches). So this is a one-sided
# alarm. A rise is a cost to explain or remove; a drop proves nothing and
# is confirmed with a timing.
#
# The counter is cachegrind without its cache simulation, which counts the
# same instructions as callgrind and keeps no call graph: optcarrot's 180
# frames took 8.4 s under it and 11.2 s under callgrind, against 0.16 s
# plain. Both numbered the same binary alike run after run.
#
# A program runs as the test suite runs it: with the words of PROG.args as
# its arguments and PROG.stdin (else nothing) as its input, and with
# SPINEL_GC_TRIM_SEC=0, since the trim after a collection is paced by the
# clock. A program is skipped, and said to be, when the reference compiler
# does not build it or its binary does not finish, or when its source can
# run differently each time (alloc_diff's rule: threads, forks, random
# numbers, the clock, the environment; INSTR_DIFF_ALL=1 keeps those). It is
# refused, which fails like a rise, when only the new compiler does not
# build it or its binary does not finish, or when the two binaries print
# different output or exit with different statuses: the faster of two
# programs that do different work is not the better one. A program both
# binaries end the same way, an uncaught exception included, is compared.
#
# A cost that is meant is accepted in the commit that brings it, with a line
#
#   Perf-accept: <program> <reason>
#
# in its message. INSTR_DIFF_ACCEPT names a file of such text (`make
# perf-diff` writes the messages of the commits it compares into one); a
# program named there, by its path, its file name or that without `.rb`,
# passes, and the line is printed with what it let through.
#
#   INSTR_DIFF_PCT=1          flag a rise of more than this many percent
#   INSTR_DIFF_MIN=100000     ... and more than this many instructions
#   INSTR_DIFF_ALLOC_PCT=2    flag allocations or bytes up by more than this
#   INSTR_DIFF_MIN_COUNT=1000   ... and more than this many allocations,
#   INSTR_DIFF_MIN_BYTES=65536  or more than this many bytes
#   INSTR_DIFF_FLAGS=         compiler flags for both sides (--int-overflow=wrap)
#   INSTR_DIFF_IGNORE=        output lines matching this regexp are not
#                             compared (optcarrot's `^fps: `)
#   INSTR_DIFF_ACCEPT=        file with the Perf-accept lines
#   INSTR_DIFF_TIMEOUT=600    seconds per compile and per run (valgrind is
#                             about 50 times slower than the program)
#   INSTR_DIFF_TOP=10         changes listed
#   INSTR_DIFF_JOBS=2         programs at a time
#
# Exit status: 0 when nothing rose past the threshold or was refused, or
# each such program is accepted; 1 otherwise; 2 on a usage or
# infrastructure error, which it also is when every program was skipped:
# a valgrind that does not run and a reference compiler that builds nothing
# look like that, and nothing was compared.
set -u
[ $# -ge 3 ] || { sed -n '3,5p' "$0" | sed 's/^# \{0,1\}//' >&2; exit 2; }
REF=$1 NEW=$2; shift 2
[ -x "$REF" ] && [ -x "$NEW" ] || { echo "instr_diff: $REF and $NEW must be spinel binaries" >&2; exit 2; }
command -v perl > /dev/null || { echo "instr_diff: needs perl (for the run timeout)" >&2; exit 2; }
command -v valgrind > /dev/null || { echo "instr_diff: needs valgrind (to count instructions)" >&2; exit 2; }
for p in "$@"; do [ -f "$p" ] || { echo "instr_diff: no program $p" >&2; exit 2; }; done
ACCEPT=${INSTR_DIFF_ACCEPT:-}
[ -z "$ACCEPT" ] || [ -r "$ACCEPT" ] || { echo "instr_diff: cannot read INSTR_DIFF_ACCEPT=$ACCEPT" >&2; exit 2; }
JOBS=${INSTR_DIFF_JOBS:-2}
T=$(mktemp -d "${TMPDIR:-/tmp}/spinel-instr-diff.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/b" "$T/r"
export INSTR_DIFF_TIMEOUT=${INSTR_DIFF_TIMEOUT:-600} INSTR_DIFF_ALL=${INSTR_DIFF_ALL:-}
export INSTR_DIFF_FLAGS=${INSTR_DIFF_FLAGS:-} INSTR_DIFF_IGNORE=${INSTR_DIFF_IGNORE:-}

# One program: `R <prog> <ref instructions> <new instructions> <ref
# allocations> <ref bytes> <new allocations> <new bytes>` (the last four `-`
# when a binary wrote no allocation report), `S <prog> <why>` for a skip or
# `X <prog> <why>` for a refusal. Each job is keyed by its input position,
# so no two paths share a file. The two binaries' names have one length:
# the name is on the program's stack, and a longer one moves it.
i=0
for p in "$@"; do i=$((i + 1)); printf '%06d:%s\n' "$i" "$p"; done | xargs -P "$JOBS" -I{} bash -c '
  k=${1%%:*}; p=${1#*:}; d=$4/b/$k; rec=$4/r/$k
  # ref: nothing to compare with; new: the change lost the program
  lost() { if [ "$1" = ref ]; then printf "S\t%s\t%s\n" "$p" "$2"; else printf "X\t%s\t%s\n" "$p" "$2"; fi > "$rec"; rm -f "$d".*; exit 0; }
  # (the group keeps the shell from announcing a run the alarm ended; the
  # program keeps the standard error of the call, which is compared)
  timed() { { perl -e "alarm shift; exec @ARGV or exit 127" "$INSTR_DIFF_TIMEOUT" "$@" 2>&3; } 3>&2 2> /dev/null; }
  shown() { if [ -n "$INSTR_DIFF_IGNORE" ]; then grep -v -E -e "$INSTR_DIFF_IGNORE" "$1"; else cat "$1"; fi; }
  if [ -z "$INSTR_DIFF_ALL" ]; then
    w=$(grep -o -w -E "(Thread|Ractor|fork|spawn|rand|srand|Random|Time\.now|clock_gettime|sleep|Socket|popen|system|ENV)" "$p" | head -1)
    [ -n "$w" ] && { printf "S\t%s\tits source can run differently each time (%s)\n" "$p" "$w" > "$rec"; exit 0; }
  fi
  args=; [ -f "$p.args" ] && args=$(cat "$p.args")
  in=/dev/null; [ -f "$p.stdin" ] && in=$p.stdin
  # the plain runs first: a program the two sides run differently is
  # refused before either is counted, which is the slow part
  for side in ref new; do
    sp=$2; [ $side = new ] && sp=$3
    timed "$sp" $INSTR_DIFF_FLAGS "$p" -o "$d.$side" > "$d.$side.cc" 2>&1
    rc=$?
    [ $rc -eq 142 ] && lost $side "the $side compiler timed out"
    [ $rc -eq 0 ] || lost $side "does not compile with the $side compiler"
    SPINEL_ALLOC_REPORT="$d.$side.rep" timed "$d.$side" $args < "$in" > "$d.$side.out" 2>&1
    rc=$?
    [ $rc -eq 142 ] && lost $side "timed out with the $side compiler"
    if [ $side = ref ]; then rref=$rc; else rnew=$rc; fi
  done
  shown "$d.ref.out" > "$d.ref.cmp"; shown "$d.new.out" > "$d.new.cmp"
  if [ $rref -ne $rnew ] || ! cmp -s "$d.ref.cmp" "$d.new.cmp"; then
    # a program that differs from itself (it prints an address, it races)
    # says nothing about the change: the reference once more
    timed "$d.ref" $args < "$in" > "$d.ref.out2" 2>&1
    rc=$?
    shown "$d.ref.out2" > "$d.ref.cmp2"
    [ $rc -eq $rref ] && cmp -s "$d.ref.cmp" "$d.ref.cmp2" || lost ref "runs differently each time"
    [ $rref -ne $rnew ] && lost new "the two binaries exit differently (ref $rref, new $rnew)"
    lost new "the two binaries print different output"
  fi
  for side in ref new; do
    SPINEL_GC_TRIM_SEC=0 timed valgrind --tool=cachegrind --cache-sim=no --cachegrind-out-file=/dev/null \
      --log-file="$d.$side.vg" "$d.$side" $args < "$in" > "$d.$side.vout" 2>&1
    rc=$?
    [ $rc -eq 142 ] && lost $side "timed out under valgrind with the $side compiler"
    n=$(sed -n "s/^==[0-9]*== I *refs: *\([0-9,][0-9,]*\)\$/\1/p" "$d.$side.vg" 2>/dev/null | tr -d , | head -1)
    [ -n "$n" ] || lost $side "no instruction count from the $side binary (exit $rc under valgrind)"
    # the counted run is the one compared: it must be the run seen above
    shown "$d.$side.vout" > "$d.$side.vcmp"
    [ $rc -eq $rref ] && cmp -s "$d.$side.vcmp" "$d.ref.cmp" || lost $side "the $side binary runs differently under valgrind (exit $rc)"
    if [ $side = ref ]; then iref=$n; else inew=$n; fi
  done
  # the side is the file, not its first line: a report can be empty
  al=$(printf -- "-\t-\t-\t-")
  [ -f "$d.ref.rep" ] && [ -f "$d.new.rep" ] && al=$(awk "
    { side = FILENAME == ARGV[1] ? 1 : 2 }
    /^alloc;/ { c[side] += \$NF }
    /^# bytes / { b[side] += \$NF }
    END { printf \"%.0f\t%.0f\t%.0f\t%.0f\", c[1], b[1], c[2], b[2] }" "$d.ref.rep" "$d.new.rep")
  printf "R\t%s\t%s\t%s\t%s\n" "$p" "$iref" "$inew" "$al" > "$rec"
  rm -f "$d".*' _ {} "$REF" "$NEW" "$T" || { echo "instr_diff: running the programs failed" >&2; exit 2; }

# The accepted programs, `<program>\t<reason>` per line; a line without a
# reason accepts nothing.
: > "$T/accept"
TAB=$(printf '\t')
[ -z "$ACCEPT" ] || sed -n "s/^[[:space:]]*Perf-accept:[[:space:]]*\([^[:space:]][^[:space:]]*\)[[:space:]][[:space:]]*\([^[:space:]].*\)\$/\1$TAB\2/p" "$ACCEPT" > "$T/accept"

cat "$T"/r/* 2>/dev/null | LC_ALL=C sort -t "$(printf '\t')" -k2,2 | LC_ALL=C awk -F'\t' \
  -v pct="${INSTR_DIFF_PCT:-1}" -v mini="${INSTR_DIFF_MIN:-100000}" \
  -v apct="${INSTR_DIFF_ALLOC_PCT:-2}" -v minc="${INSTR_DIFF_MIN_COUNT:-1000}" \
  -v minb="${INSTR_DIFF_MIN_BYTES:-65536}" -v top="${INSTR_DIFF_TOP:-10}" -v total=$# \
  -v flags="$INSTR_DIFF_FLAGS" -v accept="$T/accept" '
  function grew(o, n, m, by) { return n - o > m && n > o * (1 + by / 100) }
  function rel(o, n) { return o > 0 ? sprintf("%+.1f%%", (n - o) * 100 / o) : (n > 0 ? "new" : "0%") }
  function absv(v) { return v < 0 ? -v : v }
  # the reason a program is accepted for, or "": by its path, its file
  # name, or that without .rb
  function accepted(p,   b) {
    b = p; sub(/.*\//, "", b)
    if (p in why) return why[p]
    if (b in why) return why[b]
    sub(/\.rb$/, "", b)
    return b in why ? why[b] : ""
  }
  function verdict(p, what,   r) {
    r = accepted(p)
    if (r != "") { acc[++na] = p " (" what "): " r; return }
    bad[++nbad] = p; badwhat[nbad] = what
  }
  BEGIN { while ((getline line < accept) > 0) { split(line, f, "\t"); why[f[1]] = f[2] } }
  $1 == "S" { skip[++ns] = $2 ": " $3; next }
  $1 == "X" { nx++; verdict($2, "refused: " $3); next }
  $1 == "R" {
    np++; prog[np] = $2; ri[np] = $3; ni[np] = $4; rc[np] = $5; rb[np] = $6; nc[np] = $7; nb[np] = $8
    tri += $3; tni += $4
    if ($3 > 0 && $4 > 0) { lg += log($4 / $3); ng++ }
    if (length($2) > wid) wid = length($2)
    if (grew($3, $4, mini, pct)) { nslow++; verdict($2, sprintf("instructions %.0f -> %.0f, %s", $3, $4, rel($3, $4))) }
    if ($5 != "-" && (grew($5, $7, minc, apct) || grew($6, $8, minb, apct))) {
      ngrew++
      verdict($2, sprintf("allocations %.0f -> %.0f, %s; bytes %.0f -> %.0f, %s", $5, $7, rel($5, $7), $6, $8, rel($6, $8)))
    }
  }
  END {
    printf "instr_diff: %d of %d programs compared%s, %d skipped, %d refused; %d rose past the threshold in instructions (+%s%% and +%.0f), %d in allocations (+%s%% and +%.0f, or +%.0f bytes)\n",
      np, total, flags != "" ? " with " flags : "", ns, nx, nslow, pct, mini, ngrew, apct, minc, minb
    if (np) {
      # (the width goes into the format: not every awk takes %-*s)
      name = "  %-" (wid < 7 ? 7 : wid) "s"
      printf name " %15s %15s %8s %8s %8s\n", "program", "ref", "new", "change", "allocs", "bytes"
      for (i = 1; i <= np; i++)
        printf name " %15.0f %15.0f %8s %8s %8s\n", prog[i], ri[i], ni[i], rel(ri[i], ni[i]),
          rc[i] == "-" ? "-" : rel(rc[i], nc[i]), rb[i] == "-" ? "-" : rel(rb[i], nb[i])
      printf name " %15.0f %15.0f %8s   (geometric mean %+.2f%%)\n", "total", tri, tni, rel(tri, tni), ng ? (exp(lg / ng) - 1) * 100 : 0
    }
    for (k = 1; k <= nbad; k++) printf "  FAIL %s: %s\n", bad[k], badwhat[k]
    for (k = 1; k <= na; k++) printf "  accepted %s\n", acc[k]
    # the largest changes in instructions, whichever way they went
    first = 1
    for (n = 1; n <= top; n++) {
      best = 0; bv = 0
      for (i = 1; i <= np; i++) {
        v = ri[i] > 0 ? absv(ni[i] - ri[i]) / ri[i] : 0
        if (!used[i] && v > bv) { bv = v; best = i }
      }
      if (!best) break
      used[best] = 1
      if (first) { print "largest changes in instructions:"; first = 0 }
      printf "  %s: %s (%+.0f, %.0f -> %.0f)\n", prog[best], rel(ri[best], ni[best]), ni[best] - ri[best], ri[best], ni[best]
    }
    for (k = 1; k <= ns; k++) print "  skipped " skip[k]
    if (nbad) exit 1
    # a job that left no record, or nothing but skips
    if (np + nx + ns != total) { print "instr_diff: " (total - np - nx - ns) " programs have no result"; exit 2 }
    if (np + nx == 0) { print "instr_diff: nothing was compared"; exit 2 }
  }'
