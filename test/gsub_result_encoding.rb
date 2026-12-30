# gsub appends what it keeps and what it puts in to an empty String of the
# receiver's encoding, so the encoding of the answer comes from the bytes that
# are in it. sub has the two encodings agree, or keeps ASCII bytes only.
def t(name)
  r = yield
  puts "#{name}: #{r.inspect} #{r.encoding}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

high = "\xFF".b
kept = "a\xFFb".b
twice = "a\xFFb\xFEc".b
text = "\u3042"

[["replaced", kept, high], ["one of two", twice, high], ["ASCII", kept, "a"], ["not found", kept, "q"],
 ["whole", high, high], ["ASCII receiver", "ab".b, "a"], ["text receiver", "a\u3044b", "a"],
 ["text replaced", "a\u3044b", "\u3044"]].each do |name, s, pat|
  [["text", text], ["bytes", high], ["ASCII", "-"], ["ASCII bytes", "-".b], ["empty", ""], ["empty bytes", "".b]].each do |rname, rep|
    t("#{name}, gsub by #{rname}") { s.gsub(pat, rep) }
    t("#{name}, sub by #{rname}") { s.sub(pat, rep) }
    t("#{name}, gsub! by #{rname}") { u = s.dup; u.gsub!(pat, rep); u }
    t("#{name}, sub! by #{rname}") { u = s.dup; u.sub!(pat, rep); u }
    t("#{name}, gsub block of #{rname}") { s.gsub(pat) { rep } }
    t("#{name}, sub block of #{rname}") { s.sub(pat) { rep } }
    t("#{name}, gsub hash of #{rname}") { s.gsub(pat, { pat => rep }) }
    t("#{name}, sub hash of #{rname}") { s.sub(pat, { pat => rep }) }
  end
end

# a Regexp
t("Regexp") { kept.gsub(/\xFF/n, text) }
t("Regexp sub") { kept.sub(/\xFF/n, text) }
t("Regexp class") { "a-b".b.gsub(/-/, text) }
t("Regexp block") { "a-b-".b.gsub(/-/) { text } }
t("Regexp hash") { "a-b-".b.gsub(/[-b]/, "-" => text, "b" => "c") }
t("Regexp mixed block") { n = 0; "a-b-".b.gsub(/-/) { (n += 1) == 1 ? text : high } }
t("Regexp group") { "a-b".b.gsub(/(-)/, "\\1#{text}\\1") }

# holders
Pair = Struct.new(:s, :rep)
class Box
  attr_accessor :s
end
q = Pair.new(kept, text)
t("Struct member") { q.s.gsub(high, q.rep) }
b = Box.new
b.s = kept.dup
b.s.gsub!(high, text)
t("attribute") { b.s }
a = [1, kept, text]
t("element") { a[1].gsub(high, a[2]) }
t("frozen") { kept.dup.freeze.gsub(high, text) }

# the receiver keeps its bytes where the call raises
u = twice.dup
begin
  u.gsub!(high, text)
rescue Encoding::CompatibilityError
  p u, u.encoding
end

# tr takes the encoding of the set that replaces a character
t("tr") { "ab".b.tr("a", text) }
t("tr not found") { "ab".b.tr("q", text) }
t("tr bytes") { "ab".tr("a", high) }
t("tr_s") { "aab".b.tr_s("a", text) }
