# Issue #867: String#match and Regexp#match return a MatchData-like
# object instead of falling through to unresolved-call emit-0.
md1 = "hello world".match(/\w+/)
puts md1[0]

md2 = /(\w+) (\w+)/.match("hello world")
puts md2[0]
puts md2[1]
puts md2[2]

md3 = "a".match(/(a)(b)?/)
puts md3[2].nil? ? "nil capture" : "bad capture"
puts "abc".match(/z/).nil? ? "nil match" : "bad match"

# Every group of a wide pattern reads, up to the last. This used to be 33
# groups, which COMPILED and was then truncated here: length answered 32 where
# CRuby answers 34, and the last two groups read nil (see RE_MAX_CAPTURES).
md4 = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa".match(/(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)(a)/)
puts md4.length
puts md4[31]
puts md4[1]
puts md4.captures.length
puts md4.captures.uniq.inspect
