# A String handed to a search of another String has to go with it: UTF-8 text
# and binary bytes, both with bytes past ASCII, share no characters, and CRuby
# raises Encoding::CompatibilityError. The bytes were compared as they were, so
# a binary subject had matches of a UTF-8 pattern and the other way round.
def t(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue Encoding::CompatibilityError, IndexError => e
  puts "#{label}: #{e.message}"
end

class Holder
  attr_accessor :text
  def initialize(text) = @text = text
  def cut(pat) = @text.gsub(pat) { "x" }
  def cut!(pat) = @text.sub!(pat, "x")
end

text = "aé"
bytes = "aé".b
[[bytes, "é"], [text, "é".b], [bytes, "a"], ["abc", "é".b], ["abc".b, "é"], [bytes, ""], ["", "é".b]].each_with_index do |(s, q), i|
  t("#{i} gsub block") { s.gsub(q) { "x" } }
  t("#{i} gsub") { s.gsub(q, "x") }
  t("#{i} gsub hash") { s.gsub(q, { q => "x" }) }
  t("#{i} gsub hash proc") { s.gsub(q, Hash.new { |_, k| k * 2 }) }
  t("#{i} sub block") { s.sub(q) { "x" } }
  t("#{i} sub") { s.sub(q, "x") }
  t("#{i} sub hash") { s.sub(q, { q => "x" }) }
  t("#{i} gsub! block") { s.dup.gsub!(q) { "x" } }
  t("#{i} gsub!") { s.dup.gsub!(q, "x") }
  t("#{i} sub! block") { s.dup.sub!(q) { "x" } }
  t("#{i} sub!") { s.dup.sub!(q, "x") }
  t("#{i} gsub enumerator") { s.gsub(q).to_a }
  t("#{i} gsub with_index") { s.gsub(q).with_index { |_, k| k.to_s } }
  t("#{i} index") { [s.index(q), s.index(q, 1), s.byteindex(q)] }
  t("#{i} rindex") { [s.rindex(q), s.rindex(q, 1), s.byterindex(q)] }
  t("#{i} scan") { s.scan(q) }
  t("#{i} scan block") { r = 0; s.scan(q) { r += 1 }; r }
  t("#{i} split") { s.split(q) }
  t("#{i} split 2") { s.split(q, 2) }
  t("#{i} partition") { s.partition(q) }
  t("#{i} rpartition") { s.rpartition(q) }
  t("#{i} include?") { s.include?(q) }
  t("#{i} start_with?") { s.start_with?(q) }
  t("#{i} end_with?") { s.end_with?(q) }
  t("#{i} delete_prefix") { s.delete_prefix(q) }
  t("#{i} delete_suffix") { s.delete_suffix(q) }
  t("#{i} delete_prefix!") { s.dup.delete_prefix!(q) }
  t("#{i} delete_suffix!") { s.dup.delete_suffix!(q) }
  t("#{i} chomp") { s.chomp(q) }
  t("#{i} tr") { s.tr(q, "x") }
  t("#{i} tr to") { s.tr("a", q) }
  t("#{i} tr_s") { s.tr_s(q, "x") }
  t("#{i} count") { s.count(q) }
  t("#{i} count 2") { s.count("a-z", q) }
  t("#{i} delete") { s.delete(q) }
  t("#{i} squeeze") { s.squeeze(q) }
  t("#{i} []") { s[q] }
  t("#{i} slice!") { x = s.dup; [x.slice!(q), x] }
  t("#{i} []=") { x = s.dup; x[q] = "x"; x }
end

# a receiver and a pattern held in an attribute, an element or a box
h = Holder.new("aé".b)
t("ivar") { h.cut("é") }
t("ivar !") { h.cut!("é") }
t("attr") { h.text.gsub("é") { "x" } }
t("attr index") { h.text.index("é") }
t("attr ascii") { h.text.gsub("a") { "é".b } }
box = ["aé".b, "é", 1]
t("boxed gsub") { box[0].gsub(box[1]) { "x" } }
t("boxed gsub 2") { box[0].gsub(box[1], "x") }
t("boxed sub hash") { box[0].sub(box[1], { "é" => 1 }) }
t("boxed include?") { box[0].include?(box[1]) }
t("boxed scan") { box[0].scan(box[1]) }
t("boxed count") { box[0].count(box[1]) }
list = ["aé".b, "bé".b]
t("mapped") { list.map { |x| x.gsub("é") { "x" } } }
t("ascii mapped") { list.map { |x| x.gsub("a") { "x" } } }

# a search that ran before the raise leaves the receiver as it was
s = "éaé".b
t("kept") { s.gsub!("é") { "x" } }
p s

# slice! finds a String past a NUL
n = "a\0bc".dup
p n.slice!("bc"), n
