#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-cext-header.XXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
ubsan=-fsanitize=undefined
# OpenBSD ships no UBSan runtime
[ "$(uname)" = OpenBSD ] && ubsan="$ubsan -fsanitize-trap=undefined"
${CC:-cc} -std=c11 -Wall -Wextra -Werror $ubsan -Iinclude test/cext/immediates.c -o "$tmp/immediates"
# what CRuby's ruby.h brings in: a -std=c11 extension reads the clock, its pid and bool (sqlite3)
cat > "$tmp/libc.c" <<'EOF'
#include <ruby.h>
struct deadline { struct timespec at; rb_pid_t owner; bool armed; };
int main(void) {
    struct deadline d;
    d.owner = getpid();
    d.armed = clock_gettime(CLOCK_MONOTONIC, &d.at) == 0;
    return d.armed && d.owner > 0 ? 0 : 1;
}
EOF
${CC:-cc} -std=c11 -Wall -Wextra -Werror -Iinclude "$tmp/libc.c" -o "$tmp/libc"
"$tmp/libc"
# and the C library headers it includes: an extension calls memcpy, calloc, snprintf, isspace and errno with no include of its own (ed25519, lz4-ruby)
cat > "$tmp/clib.c" <<'EOF'
#include <ruby.h>
static int sum(int n, ...) { va_list ap; int t = 0; va_start(ap, n); while (n-- > 0) t += va_arg(ap, int); va_end(ap); return t; }
int main(void) {
    char buf[16], *copy = calloc(4, 1);
    errno = 0;
    memcpy(copy, "ab", 3);
    snprintf(buf, sizeof buf, "%s%d", copy, sum(2, 1, 2));
    free(copy);
    return strcmp(buf, "ab3") == 0 && isspace(' ') && strcasecmp("A", "a") == 0 && errno == 0 ? 0 : 1;
}
EOF
${CC:-cc} -std=c11 -Wall -Wextra -Werror -Iinclude "$tmp/clib.c" -o "$tmp/clib"
"$tmp/clib"
# and the file mkmf's create_header wrote, which CRuby's config.h includes (raindrops)
printf '#define HAVE_SAMPLE 3\n' > "$tmp/extconf.h"
cat > "$tmp/extconf.c" <<'EOF'
#include <ruby.h>
int main(void) { return HAVE_SAMPLE == 3 && SIZEOF_OFF_T == sizeof(off_t) ? 0 : 1; }
EOF
${CC:-cc} -std=c11 -Wall -Wextra -Werror -Iinclude -I"$tmp" '-DRUBY_EXTCONF_H="extconf.h"' "$tmp/extconf.c" -o "$tmp/extconf"
"$tmp/extconf"
"$tmp/immediates"
for api in RBASIC ROBJECT RSTRUCT; do
    printf '#include <ruby.h>\nint main(void) { return %s(Qnil) != 0; }\n' "$api" > "$tmp/refuse.c"
    if ${CC:-cc} -O2 -Iinclude -c "$tmp/refuse.c" -o "$tmp/refuse.o" > "$tmp/error" 2>&1; then
        echo "cext-header-test: FAIL ($api accepted)"; exit 1
    fi
    grep -q "CRuby object layout is not provided" "$tmp/error"
done
printf '#include <ruby.h>\nint main(void) { return (int)rb_eval_string("1"); }\n' > "$tmp/refuse.c"
if ${CC:-cc} -O2 -Iinclude -c "$tmp/refuse.c" -o "$tmp/refuse.o" > "$tmp/error" 2>&1; then
    echo 'cext-header-test: FAIL (eval accepted)'; exit 1
fi
grep -q 'Ruby eval requires' "$tmp/error"
# An object with inline accessors names the layout it was compiled for: without a
# runtime of that layout it does not link, also where the link drops what nothing uses.
drop=-Wl,--gc-sections
[ "$(uname)" = Darwin ] && drop=-Wl,-dead_strip
cat > "$tmp/inline.c" <<'EOF'
#include <ruby.h>
int main(void) { return FIX2LONG(LONG2FIX(-3)) + 3 != 0; }
EOF
cat > "$tmp/layout.c" <<'EOF'
#include <ruby.h>
const int SP_CEXT_DIRECT_ABI_SYMBOL = SP_CEXT_DIRECT_ABI;
EOF
if echo '#include <ruby.h>' | ${CC:-cc} -DSP_CEXT_INLINE -Iinclude -dM -E -xc - | grep -q 'define SP_CEXT_INLINE_ACCESSORS'; then
    ${CC:-cc} -std=c11 -O2 -Wall -Wextra -Werror -DSP_CEXT_INLINE -Iinclude -c "$tmp/inline.c" -o "$tmp/inline.o"
    ${CC:-cc} -std=c11 -O2 -DSP_CEXT_INLINE -Iinclude -c "$tmp/layout.c" -o "$tmp/layout.o"
    if ${CC:-cc} $drop "$tmp/inline.o" -o "$tmp/inline" > "$tmp/error" 2>&1; then
        echo 'cext-header-test: FAIL (inline accessors linked without their layout)'; exit 1
    fi
    grep -q sp_cext_direct_abi "$tmp/error"
    ${CC:-cc} $drop "$tmp/inline.o" "$tmp/layout.o" -o "$tmp/inline"
    "$tmp/inline"
fi
echo 'cext-header-test: pass'
