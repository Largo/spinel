#!/bin/sh
# range_audit_test.sh -- the audit of tools/range_audit.sh sees a broken bound.
#
# `make range-audit-test` runs it from the root with SPINEL, CC and SP_RT_LIB
# set. It builds the C of one program twice with SP_RANGE_AUDIT: as it is,
# which must run, and with a bound its operand passes, which must end it.
dir=build/range-audit
mkdir -p "$dir" || exit 2
fail() { echo "range-audit-test: FAIL ($1)"; sed -n 1,5p "$2"; exit 1; }
$SPINEL test/fixtures/range_audit.rb -c --force --no-line-map -o "$dir/good.c" >"$dir/log" 2>&1 || fail "no C" "$dir/log"
grep -q 'sp_int_rg(add,' "$dir/good.c" || fail "the program has no proved operator" "$dir/log"
sed 's/sp_int_rg(add, [0-9]*, [0-9]*, [0-9]*,/sp_int_rg(add, 1, 1, 2,/' "$dir/good.c" >"$dir/bad.c"
for v in good bad; do
  $CC -O0 -w -DSP_RANGE_AUDIT -Ilib "$dir/$v.c" "$SP_RT_LIB" -lm -lpthread -o "$dir/$v" 2>"$dir/log" || fail "$v.c does not build" "$dir/log"
  "$dir/$v" >"$dir/$v.out" 2>&1
done
[ "$(cat "$dir/good.out")" = 3 ] || fail "a bound that holds ended the program" "$dir/good.out"
grep -q 'sp: range claim broken' "$dir/bad.out" || fail "a broken bound did not end the program" "$dir/bad.out"
echo "range-audit-test: pass"
