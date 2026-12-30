#!/usr/bin/env bash
# perf_diff.sh -- the run-cost gate: does this tree's compiler make optcarrot
# or a benchmark execute more than the compiler of a reference revision does?
#
#   tools/perf_diff.sh [REF-REV]        (make perf-diff [REF=rev])
#
# An upstream sync once took a quarter of optcarrot's frame rate with every
# test green: the tests compare answers, and `make optcarrot` prints a frame
# rate nothing reads. This compares this tree's bin/spinel with the compiler
# of REF-REV (default: the merge-base of HEAD and origin/master) by
# tools/instr_diff.sh, which counts executed instructions and allocations
# and fails on a rise, over
#
#   optcarrot, 180 frames, in the default Integer mode (raise)
#   optcarrot in --int-overflow=wrap
#   PERF_DIFF_PROGS (default: benchmark/bm_*.rb; the ones that read the
#     clock, draw random numbers or start threads are skipped)
#
# The reference compiler is the one tools/gate_costs.sh builds and keeps,
# build/costref/<sha>; REF_SPINEL names another tree's bin/spinel to use
# instead. The messages of the commits REF-REV..HEAD are where a cost is
# accepted: a line `Perf-accept: <program> <reason>` (optcarrot by that
# name) lets the program pass, and is printed.
#
#   PERF_DIFF_OPTCARROT=  the packed optcarrot source (make perf-diff packs
#                         it into build/perf-diff/optcarrot.rb); without it
#                         optcarrot is left out, and said to be
#   PERF_DIFF_JOBS=2      programs counted at a time; the reference build's -j
#   PERF_DIFF_COPT=       the C flags of the reference's runtime and compiler
#                         (make perf-diff passes this tree's COPT: a runtime
#                         built at another level is another program)
#   INSTR_DIFF_*          the thresholds, as tools/instr_diff.sh reads them
#
# On the base itself (HEAD is the reference and nothing a program is built
# from is changed), or where no reference can be found (no origin/master),
# it says so and passes, as gate-costs does.
#
# Exit status: 0, 1 when a program rose past a threshold or could not be
# compared and no commit accepts it, 2 when the gate could not run.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT" || exit 2
NEW=$ROOT/bin/spinel
[ -x "$NEW" ] || { echo "perf-diff: build bin/spinel first" >&2; exit 2; }
command -v valgrind > /dev/null || { echo "perf-diff: needs valgrind (to count instructions)" >&2; exit 2; }
JOBS=${PERF_DIFF_JOBS:-2}
REV=${1:-}
if [ -z "$REV" ]; then
  REV=$(git merge-base HEAD origin/master 2>/dev/null) || { echo "perf-diff: skipped (no origin/master to compare with)"; exit 0; }
fi
SHA=$(git rev-parse --verify -q "$REV^{commit}") || { echo "perf-diff: unknown revision $REV" >&2; exit 2; }
if [ "$SHA" = "$(git rev-parse HEAD)" ] && [ -z "$(git status --porcelain -- src lib packages builtins Makefile common.mk mk)" ]; then
  echo "perf-diff: skipped (this tree is the reference ${SHA:0:9})"; exit 0
fi
REFSP=${REF_SPINEL:-}
if [ -z "$REFSP" ]; then
  # the path is the last line gate_costs.sh prints when asked for the
  # reference alone; what it says on the way goes to the reader
  out=$(env GATE_COST_REF_ONLY=1 GATE_COST_JOBS="$JOBS" ${PERF_DIFF_COPT+"GATE_COST_COPT=$PERF_DIFF_COPT"} tools/gate_costs.sh "$SHA") || { [ -z "$out" ] || echo "$out" >&2; exit 2; }
  REFSP=$(printf '%s\n' "$out" | tail -n 1)
fi
[ -x "$REFSP" ] || { echo "perf-diff: no reference compiler at ${REFSP:-build/costref/$SHA}" >&2; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/spinel-perf-diff.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
if [ -z "${INSTR_DIFF_ACCEPT:-}" ]; then
  git log --format=%B "$SHA..HEAD" > "$T/accept" 2>/dev/null
  export INSTR_DIFF_ACCEPT=$T/accept
fi
export INSTR_DIFF_JOBS=$JOBS
echo "perf-diff: against ${SHA:0:9} ($REFSP)"

# Optcarrot prints its frame rate, so it reads the clock, once a frame: the
# same number of instructions each run, and a `fps:` line that is not
# compared. One program keeps one core busy, so the two modes run side by
# side.
OC=${PERF_DIFF_OPTCARROT:-}
status=0 ran=0
worse() { [ "$1" -le "$status" ] || status=$1; }
# (instr_diff.sh answers 2 when it skipped the one program it was given)
optcarrot() {
  INSTR_DIFF_ALL=1 INSTR_DIFF_IGNORE='^fps: ' INSTR_DIFF_FLAGS=$1 tools/instr_diff.sh "$REFSP" "$NEW" "$OC" > "$2" 2>&1
}
if [ -n "$OC" ] && [ -f "$OC" ]; then
  ran=1
  if [ "$JOBS" -gt 1 ]; then
    optcarrot "" "$T/raise" & pid=$!
    optcarrot --int-overflow=wrap "$T/wrap"; worse $?
    wait "$pid"; worse $?
  else
    optcarrot "" "$T/raise"; worse $?
    optcarrot --int-overflow=wrap "$T/wrap"; worse $?
  fi
  cat "$T/raise" "$T/wrap"
else
  echo "perf-diff: optcarrot left out (no packed source; make perf-diff packs it)"
fi
# shellcheck disable=SC2086
set -- ${PERF_DIFF_PROGS-benchmark/bm_*.rb}
if [ $# -gt 0 ]; then
  ran=1
  # (a name that is no file, an unmatched pattern too, is an error there)
  tools/instr_diff.sh "$REFSP" "$NEW" "$@"; worse $?
else
  echo "perf-diff: no benchmark compared (PERF_DIFF_PROGS is empty)"
fi
[ "$ran" = 1 ] || worse 2   # nothing was compared
case $status in
  0) echo "perf-diff: pass";;
  1) echo "perf-diff: FAIL: remove the cost, or accept it in a commit message of the change with a line 'Perf-accept: <program> <reason>'";;
  *) echo "perf-diff: could not run (see above)" >&2; status=2;;
esac
exit $status
