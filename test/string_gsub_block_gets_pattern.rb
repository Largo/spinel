# The block of gsub and sub with a String pattern is handed the pattern itself,
# as in CRuby, not a copy of the text it matched: its encoding is the
# pattern's, a write to it is a write to the pattern, and a gsub searches on
# for what the pattern has become.
def t(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue FrozenError, Encoding::CompatibilityError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

class Holder
  attr_accessor :pat
  def initialize(pat) = @pat = pat
  def grow(s) = s.gsub(@pat) { @pat << "b"; "x" }
end

# written by the block
t("append") { pat = "a".dup; ["aab".gsub(pat) { pat << "b"; "x" }, pat] }
t("append !") { pat = "a".dup; s = "aab".dup; [s.gsub!(pat) { pat << "b"; "x" }, s] }
t("append to the parameter") { pat = "a".dup; ["aabab".gsub(pat) { |m| m << "b"; "x" }, pat] }
t("upcase!") { pat = "a".dup; ["aAab".gsub(pat) { |m| m.upcase! }, pat] }
t("sub") { pat = "a".dup; ["aAab".sub(pat) { |m| m << "q" }, pat] }
t("sub!") { pat = "a".dup; s = "aab".dup; [s.sub!(pat) { |m| m << "q"; "z" }, s, pat] }
t("clear") { pat = "a".dup; "aab".gsub(pat) { pat.clear; "x" } }
t("replace") { pat = "a".dup; "aab".gsub(pat) { pat.replace("b"); "x" } }
t("shorter") { pat = "aa".dup; "aaaab".gsub(pat) { pat.chop!; "x" } }
t("broken") { pat = "a".dup; "aaé".gsub(pat) { pat.replace("\xC3"); "x" } }
t("other encoding") { pat = "a".dup; "aaé".gsub(pat) { pat.replace("\xC3".b); "x" } }
t("ivar") { Holder.new("a".dup).grow("aab") }
t("attr") { h = Holder.new("a".dup); "aab".gsub(h.pat) { h.pat << "b"; "x" } }
$pat = "a".dup
t("global") { "aab".gsub($pat) { $pat << "b"; "x" } }
t("element") { a = ["a".dup]; "aab".gsub(a[0]) { a[0] << "b"; "x" } }
t("boxed") { a = ["a".dup, 1]; "aab".gsub(a[0]) { a[0] << "b"; "x" } }
t("boxed parameter") { a = ["a".dup, 1]; "aab".gsub(a[0]) { |m| m << "b"; "x" } }
t("by a method") { pat = "a".dup; grow = -> { pat << "b" }; "aab".gsub(pat) { grow.call; "x" } }
t("enumerator") { pat = "a".dup; "aab".gsub(pat).with_index { |m, i| m << "b"; i.to_s } }
t("scan") { pat = "a".dup; r = []; "aab".scan(pat) { |m| r << m; pat << "b" }; r }

# the object
t("equal?") { pat = "a".dup; r = []; "aab".gsub(pat) { |m| r << m.equal?(pat); "x" }; r }
t("kept") { pat = "a".dup; r = []; "aab".gsub(pat) { |m| r << m; "x" }; pat << "z"; r }
t("literal frozen?") { "aab".gsub("a") { |m| m.frozen?.to_s } }
t("literal write") { "aab".gsub("a") { |m| m << "x" } }
t("regexp frozen?") { "aab".gsub(/a/) { |m| m.frozen?.to_s } }
t("regexp write") { "aab".gsub(/a/) { |m| m << "x" } }

# its encoding
bin = "b".b
t("encoding") { "ab".gsub(bin) { |m| m.encoding.to_s } }
t("encoding of a literal") { "ab".b.gsub("b") { |m| m.encoding.to_s } }
t("sub encoding") { "ab".sub(bin) { |m| m.encoding.to_s } }
t("sub! encoding") { s = "ab".dup; s.sub!(bin) { |m| m.encoding.to_s }; s }
t("Shift_JIS") { "ab".gsub("b".dup.force_encoding("Shift_JIS")) { |m| m.encoding.to_s } }
t("*rest") { "ab".gsub(bin) { |*m| "#{m.size}#{m[0].encoding}" } }
t("it") { "ab".gsub(bin) { it.encoding.to_s } }
t("_1") { "ab".gsub(bin) { _1.encoding.to_s } }
t("&:sym") { "ab".gsub(bin, &:upcase) }
t("&proc") { pr = proc { |m| m.encoding.to_s }; "ab".gsub(bin, &pr) }
t("two") { "ab".gsub(bin) { |m, n| [m.encoding, n].inspect } }
t("default") { "ab".gsub(bin) { |m = 1| m.encoding.to_s } }
t("boxed encoding") { [bin, 1].first(1).map { |q| "ab".gsub(q) { |m| m.encoding.to_s } } }
t("boxed regexp") { [/b/, 1].first(1).map { |q| "ab".gsub(q) { |m| m.encoding.to_s } } }
t("boxed rest") { [bin, 1].first(1).map { |q| "ab".gsub(q) { |*m| m[0].encoding.to_s } } }
t("$&") { "ab".gsub(bin) { |m| $&.encoding.to_s } }
