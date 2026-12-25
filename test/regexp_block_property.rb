# The Unicode blocks, the emoji properties past Emoji_Presentation, two code
# point properties and the long names of the POSIX brackets, as CRuby reads them.
p "a\u{FE0F}b\u{E0101}c".scan(/[\p{In Variation Selectors}\p{In_Variation_Selectors_Supplement}]/).map(&:ord)
p "x\u2190\u21FF\u2200".scan(/\p{In_Arrows}/).map(&:ord), "\u2190".match?(/\P{InArrows}/)
p "aé".scan(/\p{In_Basic_Latin}/), "aé".scan(/\p{^in-basic-latin}/)
p "\u{1F44D}\u{1F3FD}".scan(/\p{EMod}/).map(&:ord), "\u{1F44D}\u{1F3FD}".scan(/\p{Emoji_Modifier_Base}/).map(&:ord)
p "1\u{1F600}".scan(/\p{Emoji_Component}/), "1\u{1F600}".scan(/\p{EPres}/).size, "\u00A9a".scan(/\p{ExtPict}/).size
p "a\u00AD\u200Bb".gsub(/\p{Default_Ignorable_Code_Point}/, ""), "\u{FFFE}\u{FFFD}".scan(/\p{NChar}/).map(&:ord)
p "aé1_ ".scan(/\p{Alphabetic}/), "a b".match?(/\p{White_Space}/), "aB".scan(/\p{Uppercase}/), "aB".scan(/\p{Lowercase}/)
p "a\u0378".scan(/\p{Assigned}/), "a\u0378".scan(/\p{Any}/).size, "fg".scan(/\p{ASCII_Hex_Digit}/)
p "\u00AD".match?(/[\p{Cc}\p{Cf}[\p{Default_Ignorable_Code_Point}&&\P{Cf}]]/)
begin
  Regexp.new("\\p{In_Nowhere}")
rescue RegexpError
  puts "RegexpError"
end
