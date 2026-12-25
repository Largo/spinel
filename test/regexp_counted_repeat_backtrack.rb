# A counted repeat {n,m} skips its optional copies to the end of the repeat.
# Skipped one at a time, a failed search in the backtracking engine placed the
# copies that matched among all m - n and ran into its step limit.
DIGESTED = /-([0-9a-zA-Z]{7,128})\.(?!digested)([^.]|.map)+\z/
p "menu-dots-horizontal-f6a5d793.svg"[DIGESTED, 1]
p "menu-dots-horizontal.svg"[DIGESTED, 1]
p "a-f6a5d793.js.map"[DIGESTED, 1]
p "x-horizontal-f6a5d793.digested.js"[DIGESTED, 1]
p "-#{"a" * 60}-"[/-[a-z]{7,128}\.(?!x)/]
p "-#{"a" * 60}-"[/-[a-z]{0,128}?\.(?!x)/]
p "ab12cd"[/(?=a)(?:[a-z]|\d){2,40}\z/]

# greedy, lazy and possessive, captures of the last copy, copies matching empty
s = "aaaab"
p s[/a{1,3}(?=a)/], s[/a{1,3}?(?=a)/], s[/a{1,3}+(?=b)/], s[/a{0,2}?(?=b)/]
p s.match(/(a){2,3}(?!c)(a?)/).to_a
p "abab".match(/(?:(a)|(b)){1,3}(?!z)/).to_a
p "aab".match(/(a?){0,4}(?=b)/).to_a
p "aab".match(/(?:(a{1,2}){1,2}b){1,2}(?!b)/).to_a
p "foofoo foo".scan(/(?:foo){1,2}(?! x)/)
p "abcabc"[/(?<=[a-c]{3})a(?:bc){0,2}/]
