#!/bin/sh
# --timing / SP_TIMING (#7236): the phases are reported on stderr in the
# documented form, nothing is reported without it, and the C is the same.
SPINEL=${SPINEL:-bin/spinel}
src=test/abstract_raise_override_return.rb
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-timing.XXXXXX") || exit 2
trap 'rm -rf "$tmp"' EXIT
ok=1
fail() { echo "timing-test: FAIL ($1)"; ok=0; }

$SPINEL -c -o "$tmp/off.c" $src 2>"$tmp/off.err" || fail "plain compile"
grep -q 'spinel-timing:' "$tmp/off.err" && fail "timing lines without the flag"
$SPINEL -c --timing -o "$tmp/on.c" $src 2>"$tmp/on.err" || fail "--timing compile"
SP_TIMING=1 $SPINEL -c -o "$tmp/env.c" $src 2>"$tmp/env.err" || fail "SP_TIMING compile"
cmp -s "$tmp/off.c" "$tmp/on.c" || fail "--timing changed the C"
cmp -s "$tmp/off.c" "$tmp/env.c" || fail "SP_TIMING changed the C"
for p in frontend analysis_fixpoint analysis codegen_program write_c; do
  grep -Eq "^spinel-timing: phase=$p ms=[0-9]+\.[0-9]( |$)" "$tmp/on.err" || fail "--timing: no $p line"
  grep -Eq "^spinel-timing: phase=$p ms=" "$tmp/env.err" || fail "SP_TIMING: no $p line"
done
grep -Eq '^spinel-timing: phase=analysis_fixpoint ms=[0-9.]+ rounds=[0-9]+' "$tmp/on.err" || fail "no round count"
# Specialization restarts inference. infer_return_types runs once per iteration.
$SPINEL -c --timing -o "$tmp/clone.c" test/type_clone_by_arg.rb 2>"$tmp/clone.err" || fail "type clone compile"
awk -F '[ =]' '
  $3 == "analysis_fixpoint" { peak = $7; if ($(NF-1) == "total_rounds") total = $NF }
  $3 == "infer_return_types" { calls = $7 }
  END { exit !(total > peak && total == calls) }
' "$tmp/clone.err" || fail "total rounds across type clones"
# the analysis phases, the re-narrowing loop, and each fixpoint pass summed
# over the rounds
for p in an_desugar_register an_pre_fixpoint an_post_fixpoint an_reconcile_check; do
  grep -Eq "^spinel-timing: phase=$p ms=[0-9.]+$" "$tmp/on.err" || fail "no $p line"
done
grep -Eq '^spinel-timing: phase=analysis_renarrow ms=[0-9.]+ rounds=[0-9]+$' "$tmp/on.err" || fail "no analysis_renarrow line"
# the C generation's phases, and the methods that took longest
for p in cg_prepare cg_preamble cg_classes cg_dispatch cg_main cg_assemble cg_write_barriers cg_finish; do
  grep -Eq "^spinel-timing: phase=$p ms=[0-9.]+$" "$tmp/on.err" || fail "no $p line"
done
grep -Eq '^spinel-timing: phase=cg_methods ms=[0-9.]+ methods=[1-9][0-9]*$' "$tmp/on.err" || fail "no cg_methods line"
grep -Eq '^spinel-timing: cg_method=[A-Za-z_][^ ]* ms=[0-9.]+$' "$tmp/on.err" || fail "no cg_method line"
grep -Eq '^spinel-timing: pass=infer_write_types ms=[0-9.]+ calls=[1-9][0-9]* changed=[0-9]+$' "$tmp/on.err" ||
  fail "no infer_write_types pass line"
[ "$(grep -c '^spinel-timing: pass=' "$tmp/on.err")" -ge 100 ] || fail "fewer than 100 pass lines"
# A clone's first write pass should already know the type of x when it sees y = x.
cat > "$tmp/local.rb" <<'RB'
def pick(x)
  y = x
  x.is_a?(Integer) ? y + 1 : y * 0.5
end
p pick(4), pick(2.0)
RB
$SPINEL -c --timing -o "$tmp/local.c" "$tmp/local.rb" 2>"$tmp/local.err" || fail "clone local compile"
grep -q 'sp_pick_ts0(' "$tmp/local.c" || fail "no type clone"
calls=$(sed -n 's/^spinel-timing: pass=infer_write_types .* calls=\([0-9]*\).*/\1/p' "$tmp/local.err")
[ -n "$calls" ] && [ "$calls" -le 10 ] || fail "clone local took $calls write passes"
# the native phases, single unit and split
$SPINEL --timing -o "$tmp/a.out" $src 2>"$tmp/cc1.err" || fail "native compile"
grep -q 'phase=cc_total ms=' "$tmp/cc1.err" || fail "no cc_total"
$SPINEL --timing --jobs=2 -o "$tmp/b.out" $src 2>"$tmp/cc2.err" || fail "split compile"
for p in cc_preprocess cc_split cc_link cc_total; do
  grep -q "phase=$p ms=" "$tmp/cc2.err" || fail "split: no $p"
done
grep -q 'phase=cc_compile ms=[0-9.]* jobs=2' "$tmp/cc2.err" || fail "split: no cc_compile jobs=2"
# more parts than compile slots (--split-parts, #10325): the parts go through
# the slots as a queue, and the program is the one a plain split builds
$SPINEL --timing --jobs=2 --split-parts=5 -o "$tmp/c.out" $src 2>"$tmp/cc5.err" || fail "split-parts compile"
grep -q 'phase=cc_compile ms=[0-9.]* jobs=2 parts=5' "$tmp/cc5.err" || fail "split-parts: no cc_compile jobs=2 parts=5"
"$tmp/c.out" > "$tmp/c.txt" 2>&1; "$tmp/b.out" > "$tmp/b.txt" 2>&1
cmp -s "$tmp/b.txt" "$tmp/c.txt" || fail "split-parts: the program answers otherwise"
# A unit of 256 KB or more goes through gcc's link-time optimization, which
# puts it on all cores; the program answers what the single unit's does, its
# rescue of a store through a nil @books included (the fault is one of the
# program's text, which the linker's markers bound). A gcc without it, or a
# linker that does not take its objects, leaves the build to the single unit
# and says nothing; an interrupt ends the build.
big="$tmp/big.rb"
cat test/integer_own_method_bignum_block.rb - > "$big" <<'RUBY'
class Shelf
  attr_reader :books
  def fill = @books = {}
  def put(k, v) = @books[k] = v
end
shelf = Shelf.new
begin
  shelf.put(:a, 1)
rescue NoMethodError
  puts "nothing to put it on"
end
shelf.fill
shelf.put(:a, 2)
p shelf.books
RUBY
$SPINEL --timing --jobs=1 -O1 -o "$tmp/one.out" "$big" 2>"$tmp/one.err" >/dev/null || fail "a mid-size program as one unit"
grep -q 'phase=cc_compile' "$tmp/one.err" && fail "--jobs=1: a cc_compile line"
"$tmp/one.out" > "$tmp/one.txt" 2>&1
cores=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 1)
version=$(cc -dumpversion 2>/dev/null)
echo 'int main(void) { return 0; }' > "$tmp/lto.c"
if [ "$(uname)" = Linux ] && [ "$cores" -gt 1 ] && ! cc --version | grep -q clang && command -v make >/dev/null &&
   [ "${tmp#*\'}" = "$tmp" ] && [ "${version%%.*}" -ge 9 ] && cc -flto -c "$tmp/lto.c" -o "$tmp/lto.o" 2>/dev/null && cc -flto=2 "$tmp/lto.o" -o "$tmp/lto" 2>/dev/null; then
  SPINEL_SPLIT_STRICT=1 $SPINEL --timing -O1 -o "$tmp/lto.out" "$big" 2>"$tmp/lto.err" >/dev/null || fail "link-time optimization"
  grep -q 'phase=cc_compile ms=[0-9.]* jobs=[0-9]* parts=[0-9]* lto$' "$tmp/lto.err" || fail "no link-time optimization"
  "$tmp/lto.out" > "$tmp/lto.txt" 2>&1
  cmp -s "$tmp/one.txt" "$tmp/lto.txt" || fail "link-time optimization: the program answers otherwise"
  # a gcc whose step $1 of the two does $2
  gcc_that() {
    rm -f "$tmp/stepped"
    cat > "$tmp/gcc" <<EOF
#!/bin/sh
case " \$* " in *" -flto -c "*) step=-c;; *" -flto="*) step=-flto=;; *) step=;; esac
[ "\$step" = $1 ] && { echo $1 >> "$tmp/stepped"; $2; }
exec cc "\$@"
EOF
    chmod +x "$tmp/gcc"
  }
  for step in -c -flto=; do
    gcc_that $step 'echo "no LTO here" >&2; exit 1'
    $SPINEL --timing --cc="$tmp/gcc" -O1 -o "$tmp/no.out" "$big" 2>"$tmp/no.err" >/dev/null || fail "a gcc that refuses $step"
    [ -e "$tmp/stepped" ] || fail "a gcc that refuses $step was not asked to"
    grep -q 'no LTO here' "$tmp/no.err" && fail "a gcc that refuses $step: its message is shown"
    "$tmp/no.out" > "$tmp/no.txt" 2>&1
    cmp -s "$tmp/one.txt" "$tmp/no.txt" || fail "a gcc that refuses $step: the program answers otherwise"
  done
  gcc_that -flto= 'kill -INT $$'
  $SPINEL --timing --cc="$tmp/gcc" -O1 -o "$tmp/int.out" "$big" 2>"$tmp/int.err" >/dev/null && fail "an interrupted link: built all the same"
  [ -e "$tmp/stepped" ] || fail "an interrupted link: no link"
  [ -e "$tmp/int.out" ] && fail "an interrupted link: a program is left"
  # not for a caller's coverage, a linker that puts the program's text behind
  # the marker, or the C of an ffi_source, which stays a call to the program
  # (this cc compiles nothing, and notes what it is asked)
  cat > "$tmp/gcc" <<EOF
#!/bin/sh
case " \$* " in *" -flto "*) echo asked >> "$tmp/asked"; exit 1;; *" -dumpversion "*|*version*|*" -dM "*) exec cc "\$@";; esac
exit 1
EOF
  lto_asked() { rm -f "$tmp/asked"; $SPINEL -O1 -o "$tmp/none.out" "$@" >/dev/null 2>&1; [ -e "$tmp/asked" ]; }
  lto_asked --cc="$tmp/gcc" "$big" || fail "the noting cc is not asked for link-time optimization"
  lto_asked --cc="$tmp/gcc --coverage" "$big" && fail "--coverage goes through link-time optimization"
  lto_asked --cc="$tmp/gcc '--coverage'" "$big" && fail "a quoted --coverage goes through link-time optimization"
  lto_asked --cc="$tmp/gcc -fuse-ld=lld" "$big" && fail "lld is given link-time optimization objects"
  { cat "$big"; echo 'module Twice; ffi_source "int twice_of(int n) { return 2 * n; }"; ffi_func :twice_of, [:int], :int; end; p Twice.twice_of(4)'; } > "$tmp/ffi.rb"
  lto_asked --cc="$tmp/gcc" "$tmp/ffi.rb" && fail "the C of an ffi_source goes through link-time optimization"
fi
# and of an --incremental build, whose cache stays in the temp directory
SPINEL_CACHE_DIR="$tmp/cache" SPINEL_INCREMENTAL_STRICT=1 $SPINEL --timing --incremental -o "$tmp/c.out" $src 2>"$tmp/cc3.err" ||
  fail "incremental compile"
for p in cc_preprocess cc_split cache_lookup cc_link cc_total; do
  grep -q "phase=$p ms=" "$tmp/cc3.err" || fail "incremental: no $p"
done
grep -q 'phase=cc_compile ms=[0-9.]* units=[0-9]* miss=[0-9]* jobs=[0-9]*' "$tmp/cc3.err" ||
  fail "incremental: no cc_compile units= miss= jobs="
# A clone returning a Range must reach the whole chain of callers in the
# same return pass. Waiting for later rounds took ten passes instead of seven.
cat > "$tmp/chain.rb" <<'RB'
def outer = middle
def middle = inner
def inner = pick(1..4)
def pick(x) = (x.is_a?(Integer) ? [x] : x).each { |i| i }
p outer, pick(2)
RB
$SPINEL -c --timing -o "$tmp/chain.c" "$tmp/chain.rb" 2>"$tmp/chain.err" || fail "clone chain compile"
grep -q 'sp_Range sp_outer(' "$tmp/chain.c" || fail "caller lost the Range return"
grep -q 'sp_pick_ts0(' "$tmp/chain.c" || fail "missing type clone"
calls=$(sed -n 's/^spinel-timing: pass=infer_return_types .* calls=\([0-9]*\).*/\1/p' "$tmp/chain.err")
[ -n "$calls" ] && [ "$calls" -le 7 ] || fail "clone chain took $calls return passes"
[ $ok -eq 1 ] && echo "timing-test: pass" || exit 1
