# A String pattern of sub and gsub that is not valid in its encoding is
# RegexpError, as CRuby makes a Regexp of it for the message, whatever the
# subject holds. It matched the first byte of a character. The searches that
# take no pattern find such a String nowhere, unless the subject is broken in
# the same way.
def t(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue RegexpError, ArgumentError, IndexError, Encoding::CompatibilityError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

[["aé", "\xC3"], ["aé", "\xA9"], ["abc", "\xC3"], ["", "\xC3"], ["a\xC3", "\xC3"], ["aé".b, "\xC3"], ["aé", "x\xE3\x81"], ["a\xC3b", "b"]].each_with_index do |(s, q), i|
  t("#{i} gsub block") { s.gsub(q) { "x" } }
  t("#{i} gsub") { s.gsub(q, "x") }
  t("#{i} gsub context") { s.gsub(q, "[\\0]") }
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
  t("#{i} scan") { s.scan(q) }
  t("#{i} index") { [s.index(q), s.byteindex(q), s.index(q, 1)] }
  t("#{i} rindex") { [s.rindex(q), s.byterindex(q)] }
  t("#{i} include?") { s.include?(q) }
  t("#{i} partition") { s.partition(q) }
  t("#{i} rpartition") { s.rpartition(q) }
  t("#{i} split") { s.split(q) }
  t("#{i} start_with?") { s.start_with?(q) }
  t("#{i} end_with?") { s.end_with?(q) }
  t("#{i} delete_prefix") { s.delete_prefix(q) }
  t("#{i} delete_suffix") { s.delete_suffix(q) }
  t("#{i} tr") { s.tr(q, "x") }
  t("#{i} count") { s.count(q) }
  t("#{i} []") { s[q] }
  t("#{i} slice!") { x = s.dup; [x.slice!(q), x] }
  t("#{i} []=") { x = s.dup; x[q] = "x"; x }
end

# a subject that is broken itself is searched for a sound pattern
box = ["a\xC3b", "\xC3", 1]
t("boxed gsub") { box[0].gsub(box[1]) { "x" } }
t("boxed gsub sound") { box[0].gsub("b", { "b" => 1 }) }
t("boxed sub") { box[0].sub(box[1], "x") }
@pat = "\xC3".dup
t("ivar") { "aé".gsub(@pat) { "x" } }
$pat = "\xC3".dup
t("global") { "aé".gsub($pat) { "x" } }
