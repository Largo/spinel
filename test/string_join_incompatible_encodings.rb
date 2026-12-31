# Two Strings join where their encodings are the same, one side is empty or,
# outside UTF-16 and UTF-32, one side is ASCII only. Every method that appends,
# joins or splices raises Encoding::CompatibilityError otherwise, and leaves
# its receiver as it was.
def t(name)
  r = yield
  puts "#{name}: #{r.inspect} #{r.encoding}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

class Box
  attr_accessor :text
  def initialize(text) = @text = text
end
Pair = Struct.new(:left, :right)
$wide = "cd".encode("UTF-16LE")

wide = "ab".encode("UTF-16LE")
empty = "".encode("UTF-16LE")
sjis = "\u3042".encode("Shift_JIS")
sjis_ascii = "ab".encode("Shift_JIS")
bytes = "\xFF".b

[["wide", wide], ["empty wide", empty], ["Shift_JIS", sjis], ["ASCII Shift_JIS", sjis_ascii],
 ["bytes", bytes], ["text", "\u3044"], ["ASCII", "q"], ["empty", ""]].each do |name, s|
  t("#{name} << literal") { u = s.dup; u << "-" }
  t("#{name} << empty literal") { u = s.dup; u << "" }
  t("literal << #{name}") { u = +"-"; u << s }
  t("text << #{name}") { u = +"\u3042"; u << s }
  t("#{name} + literal") { s + "-" }
  t("text + #{name}") { "\u3042" + s }
  t("#{name} + wide") { s + wide }
  t("#{name} + Shift_JIS") { s + sjis }
  t("interpolation of #{name}") { "a#{s}" }
  t("interpolation of #{name} first") { "#{s}a" }
  t("interpolation of #{name} alone") { "#{s}" }
  t("interpolation of #{name} and wide") { "#{s}#{wide}" }
  t("interpolation of #{name} and Shift_JIS") { "#{s}-#{sjis}" }
  t("concat of #{name}") { u = s.dup; u.concat("-", s) }
  t("prepend to #{name}") { u = s.dup; u.prepend("-") }
  t("insert into #{name}") { u = s.dup; u.insert(0, "-") }
  t("[]= in #{name}") { u = "xyz".dup; u[1] = s; u }
  t("join of #{name}") { ["a", s].join }
  t("join of #{name} first") { [s, wide].join }
  t("join by #{name}") { ["a", "b"].join(s) }
  t("join of Integers by #{name}") { [1, 2].join(s).b } unless name == "wide"
  t("% of #{name}") { "a%s" % [s] }
  t("% of #{name} first") { "%s%s" % [s, sjis] }
  t("% of #{name} by name") { "%{s}|" % { s: s } }
  t("* of #{name}") { s * 2 }
end

# holders of the receiver and the operand
t("ivar") { b = Box.new(wide.dup); b.text << "-" }
t("Struct member") { q = Pair.new(wide, "-"); q.left + q.right }
t("global") { "-" + $wide }
t("block") { u = +"x"; [wide].each { |w| u << w }; u }
t("Array element") { a = [1, wide]; "a#{a[1]}" }
t("inject") { ["a", wide].inject(:+) }
t("sum") { [wide, wide].sum("") }
t("sum of a literal") { [wide].sum("a") }
t("gsub block") { "a-b".gsub("-") { wide } }
t("gsub hash") { "a-b".gsub("-", "-" => wide) }
t("gsub String") { "a-b".gsub("-", wide) }
t("gsub of all") { "--".gsub("-", wide) }
t("sub Regexp") { "a-b".sub(/-/, wide) }

# nothing is appended by a call that raises
u = wide.dup
begin
  u << "-"
rescue Encoding::CompatibilityError
  p u, u.encoding, u.bytesize
end
u = +"\u3042"
begin
  u.concat("-", sjis)
rescue Encoding::CompatibilityError
  p u, u.encoding, u.bytesize
end
frozen = "x".encode("UTF-16LE").freeze
begin
  frozen << "-"
rescue => e
  puts e.class
end

# an empty receiver takes the encoding of what is appended, and a cleared one
# keeps its own for a compatible operand
u = +""
u << wide
p u, u.encoding
u.clear
u << wide << wide
p u, u.encoding

# an Integer is a character of the receiver's encoding
u = wide.dup
u << 97 << 0x3042
p u, u.encoding
u = sjis.dup
u << 0x82A2 << 98
p u, u.encoding
begin
  u << 0x82
rescue RangeError => e
  puts e.message
end

# a width counts the characters of the argument, and %c takes the first
p "%3s|%-3s|%.1s|" % [sjis, sjis, sjis + sjis]
p "%3c|%-3c|" % [sjis + "b", sjis]
p "%c" % [wide]
p wide.ljust(3).bytes, wide.rjust(3).bytes, wide.center(4).bytes, wide.ljust(2)
# (an Integer's digits are US-ASCII in CRuby's message)
begin
  [1, 2].join(wide)
rescue Encoding::CompatibilityError => e
  puts e.class
end
