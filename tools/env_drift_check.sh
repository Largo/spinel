#!/bin/sh
# env_drift_check.sh -- every environment name the runtime reads is part of
# the result cache's fingerprint, or is explained.
#
#   tools/env_drift_check.sh [-v] [DIR...]
#
# A test binary runs with the environment `make` was started in. The result
# cache replays a stored pass only when its key is the same, so a variable
# that changes what the runtime does has to be in the key: its fingerprint
# takes every exported SPINEL_*, RUBY_THREAD_*, LANG, LC_* and TZ, and the
# two names the bundled packages read (tools/result_cache.sh: RC_ENV_ERE,
# RC_ENV). This check keeps that true as the runtime grows. It lists the
# names that the C sources under lib/ and packages/ and the Ruby sources
# under builtins/ and packages/ (or each DIR's) read:
#   - in C getenv("NAME"), and the Windows spellings _wgetenv(L"NAME") and
#     GetEnvironmentVariable(L"NAME", ...);
#   - in C a "SPINEL_..." string literal wherever it stands, since the
#     runtime also hands such a name to a helper that reads it;
#   - in Ruby ENV["NAME"], and ENV.fetch, key?, include?, has_key? and
#     member? of a literal name;
#   - a read whose name is computed, and any other use of Ruby's ENV, listed
#     under its file as `@path`.
# and fails for one that `tools/result_cache.sh fp-covers` does not answer
# for and tools/env_drift.allow does not list with a reason: a name the
# fingerprint leaves out on purpose (RC_ENV_SKIP) fails here too once the
# runtime reads it. Comments are not read. A line of the allow file that
# names nothing the sources read prints a reminder and does not fail.
#
# -v lists every name with where it is read and how it is answered for.
# Exit status: 0 nothing unexplained, 1 some name is, 2 the check itself
# could not run.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
RC=$ROOT/tools/result_cache.sh
ALLOW=${ENV_DRIFT_ALLOW:-$ROOT/tools/env_drift.allow}
verbose=0
if [ "${1-}" = -v ]; then verbose=1; shift; fi
whole=0
if [ $# -eq 0 ]; then whole=1; cd "$ROOT" || exit 2; set -- lib packages builtins; fi
[ -f "$ALLOW" ] || { echo "env-drift-check: no $ALLOW" >&2; exit 2; }
command -v perl >/dev/null 2>&1 || { echo "env-drift-check: needs perl" >&2; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/spinel-env-drift.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

# reads: `NAME<tab>FILE:LINE`, the first place each name is read. A
# package's test/ holds Ruby programs and their fixtures, and an extconf.rb
# runs when a gem is built: neither is the runtime.
find "$@" -type f \( -name '*.c' -o -name '*.h' -o -name '*.inc' -o -name '*.def' -o -name '*.rb' \) 2>/dev/null |
  grep -v -e '^packages/[^/]*/test/' -e '/extconf\.rb$' | LC_ALL=C sort > "$T/files" || exit 2
[ -s "$T/files" ] || { echo "env-drift-check: no source under $*" >&2; exit 2; }
perl -e '
  my (%first, @order);
  sub note { my ($n, $at) = @_; return if exists $first{$n}; $first{$n} = $at; push @order, $n }
  while (my $f = <STDIN>) {
    chomp $f;
    open my $fh, "<", $f or die "env-drift-check: cannot read $f: $!\n";
    local $/; my $s = <$fh>; close $fh;
    if ($f =~ /\.rb$/) {
      # whole-line comments and =begin blocks out, line breaks kept
      $s =~ s{^=begin\b.*?^=end\b[^\n]*|^[ \t]*\#[^\n]*}{ join("", $& =~ /\n/g) }gmse;
      while ($s =~ /(?<![\w:.\x27"])ENV\b(?:(?:\[|\.(?:fetch|key\?|include\?|has_key\?|member\?)[( ])\s*(["\x27])([^"\x27\\#]*)\1)?/g) {
        my $line = 1 + (substr($s, 0, $-[0]) =~ tr/\n//);
        note(defined $2 ? $2 : "\@$f", "$f:$line");
      }
      next;
    }
    # comments out, string and character literals kept, line breaks kept
    $s =~ s{("(?:[^"\\\n]|\\.)*"|\x27(?:[^\x27\\\n]|\\.)*\x27)|/\*.*?\*/|//[^\n]*}
           { defined $1 ? $1 : join("", $& =~ /\n/g) }gse;
    while ($s =~ /\b((?:secure_)?getenv|_wgetenv|GetEnvironmentVariable[AW]?)\s*\(\s*(?:L?"([^"\\]*)"\s*[,)])?|"(SPINEL_[A-Za-z0-9_]+)"/g) {
      my $line = 1 + (substr($s, 0, $-[0]) =~ tr/\n//);
      note(defined $3 ? $3 : defined $2 ? $2 : "\@$f", "$f:$line");
    }
  }
  print "$_\t$first{$_}\n" for @order' < "$T/files" > "$T/reads" || exit 2

# allow: `NAME<tab>REASON`
sed -e 's/^[[:space:]]*//' -e '/^#/d' -e '/^$/d' "$ALLOW" |
  sed -E 's/^([^[:space:]]+)[[:space:]]*/\1	/' > "$T/allow"
bad=0
while IFS='	' read -r name reason; do
  if [ -z "$reason" ]; then echo "env-drift-check: $ALLOW lists $name with no reason"; bad=1; fi
done < "$T/allow"

names=$(cut -f1 "$T/reads" | grep -v '^@')
# shellcheck disable=SC2086
sh "$RC" fp-covers $names > "$T/uncovered"
case $? in 0|1) ;; *) echo "env-drift-check: $RC fp-covers failed" >&2; exit 2;; esac
grep '^@' "$T/reads" | cut -f1 >> "$T/uncovered"

covered=0; explained=0
while IFS='	' read -r name at; do
  if ! grep -qxF -- "$name" "$T/uncovered"; then
    covered=$((covered + 1))
    [ $verbose = 1 ] && echo "fingerprint  $name ($at)"
  elif reason=$(awk -F'\t' -v n="$name" '$1 == n { print $2; found = 1; exit } END { exit !found }' "$T/allow"); then
    explained=$((explained + 1))
    [ $verbose = 1 ] && echo "allowed      $name ($at): $reason"
  else
    bad=1
    case $name in
      @*) echo "env-drift-check: $at reads an environment variable by a computed name. Say in $ALLOW (as $name) why no stored pass depends on it" ;;
      *)  if printf '%s\n' "$name" | grep -q '^SPINEL_'; then
            echo "env-drift-check: $at reads $name, which tools/result_cache.sh leaves out of the fingerprint (RC_ENV_SKIP): take it off that list"
          else
            echo "env-drift-check: $at reads $name, which the result cache's fingerprint does not cover: a stored pass would be replayed under another value. Add it to RC_ENV in tools/result_cache.sh, or say in $ALLOW why no stored pass depends on it"
          fi ;;
    esac
  fi
done < "$T/reads"

# (only when the whole runtime was read: a DIR holds a part of the names)
[ $whole = 1 ] && cut -f1 "$T/allow" | while read -r name; do
  cut -f1 "$T/reads" | grep -qxF -- "$name" ||
    echo "env-drift-check: $ALLOW lists $name, which no source reads any more: remove the line"
done

total=$(grep -c . "$T/reads")
if [ $bad = 0 ]; then
  echo "env-drift-check: pass ($total names read: $covered in the fingerprint, $explained explained in ${ALLOW#"$ROOT"/})"
else
  echo "env-drift-check: FAIL"
  exit 1
fi
