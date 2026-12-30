# tools/instr_diff.sh runs each program built by both compilers under
# valgrind and fails on the ones that execute more instructions, or
# allocate more, past the thresholds. A rise under the threshold or under
# the floor of instructions, and a fall, pass. A program whose two binaries
# print or exit differently, or that only the new compiler does not build,
# is refused, which fails too; one the reference does not build, one that
# prints differently each run and one whose source reads the clock are
# skipped. A `Perf-accept: <program> <reason>` line in the text
# INSTR_DIFF_ACCEPT names lets its program pass and is printed; without a
# reason it accepts nothing. A run that compared nothing, or was given a
# program that is not there, exits 2. INSTR_DIFF_FLAGS reaches both compilers,
# INSTR_DIFF_PCT moves the threshold, INSTR_DIFF_IGNORE leaves lines out of
# the comparison, and a job count xargs refuses or an accept file that is
# not there exits 2. The compilers and valgrind are stand-ins with fixed
# numbers; `make instr-diff-test` runs the real ones.
puts `bash tools/instr_diff_test.sh mock`
