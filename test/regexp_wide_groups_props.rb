# More than 31 groups, a slice of $~, a block for gsub!($&) on a String
# subclass, and the identifier and ignorable properties: what the Textile
# formatter of Redmine and the lexers of rouge ask for.
src = (1..49).map { |i| "(#{(96 + (i - 1) % 26 + 1).chr})" }.join
str = (1..49).map { |i| (96 + (i - 1) % 26 + 1).chr }.join
m = Regexp.new(src).match(str)
p m.size, m[32], m[33], m[49], m.captures.last(3)
p m.begin(40), m.pre_match, m.post_match
p Regexp.new("(?:#{(1..40).map { |i| "(#{i};)" }.join("|")})+\\40").match("3;17;40;40;")[40]

if "ab:cd" =~ /(\w+):(\w+)/
  p $~[1..2], $~[0, 2], $~[1..], $~[-1..]
end

class Doc < String
  def upcase_all(re)
    gsub!(re) { $&.upcase }
    self
  end

  def swap
    if self =~ /b+/
      gsub!($&) { "<#{$&}>" }
    end
    self
  end
end
puts Doc.new("abba").upcase_all(/b/), Doc.new("abba").swap
[Doc.new("xbbx"), "ybby"].each { |t| t = t.dup; t =~ /b+/; r = $&; t.gsub!(r) { "-" }; puts t }

p "ab\u00e9_1".scan(/\p{XID_Start}/), "a1_\u00b7-".scan(/\p{XIDC}/)
p "_1\u2118".scan(/\p{XIDS}/), "a b".scan(/\P{XID_Continue}/)
p "a\u200bb\u00adc\ufe0f".gsub(/\p{Default_Ignorable_Code_Point}/, ""), "a\u200b".match?(/\p{DI}/), "a".match?(/\p{DI}/)
/(a)(b)/ =~ "ab"; p $~[((/(x)(y)/ =~ "xy"); 1)..2]
