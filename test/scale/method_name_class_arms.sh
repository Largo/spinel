#!/bin/sh
# Scale check: `o.method(name)` with a name only the run knows takes an arm for a class method of the program only
# where the receiver may hold the method's class. In a program that uses no class as a value the C of that call must
# not grow with the class methods, so the C bytes the call adds at four times the class methods stay nearly the same
# (2.75x when each class method was an arm).
set -eu
spinel=$1
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-method-arms.XXXXXX")
trap 'rm -rf "$tmp"' EXIT

# gen CLASS_METHODS BODY: twenty classes with that many class methods each, and a method of that body
gen() {
  i=1
  while [ "$i" -le 20 ]; do
    printf 'class C%s\n  def m%s = %s\n' "$i" "$i" "$i"
    j=1
    while [ "$j" -le "$1" ]; do
      printf '  def self.k%s_%s(a, b = 2) = [a, b]\n' "$i" "$j"
      j=$((j + 1))
    done
    printf 'end\np C%s.k%s_1(1), C%s.new.m%s\n' "$i" "$i" "$i" "$i"
    i=$((i + 1))
  done
  printf '[C1.new].each_with_index { |o, i| p o.m1 + i }\n'
  printf 'def get(o, n) = %s\n' "$2"
  printf 'p get(C1.new, "m1" + ARGV[0].to_s), get("s", "size" + ARGV[0].to_s), get([1], "size" + ARGV[0].to_s)\n'
}

# the bytes the call adds
added() {
  gen "$1" 'o.method(n)' > "$tmp/call.rb"
  gen "$1" '[o, n]' > "$tmp/none.rb"
  "$spinel" -c -o "$tmp/call.c" "$tmp/call.rb" 2> "$tmp/err" || { cat "$tmp/err" >&2; exit 1; }
  "$spinel" -c -o "$tmp/none.c" "$tmp/none.rb" 2> "$tmp/err" || { cat "$tmp/err" >&2; exit 1; }
  echo $(($(wc -c < "$tmp/call.c") - $(wc -c < "$tmp/none.c")))
}

a=$(added 5)
b=$(added 20)
awk -v a="$a" -v b="$b" 'BEGIN {
  printf "scale-test: the C of a method(name) call at 4x the class methods is %.2fx (%d, %d bytes; limit 1.50)\n", b / a, a, b
  exit (a <= 0 || b / a > 1.5)
}' || { echo "scale-test: FAIL (method(name) takes an arm per class method, see dsend_holds_class)" >&2; exit 1; }
