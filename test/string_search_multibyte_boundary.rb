# A String is found only where a character begins: the second byte of a
# Shift_JIS character can be an ASCII letter, and that one is no match.
def t(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

s = "\x83\x62b\x83\x62".dup.force_encoding("Shift_JIS")
o = "\x83\x62xb\x83\x62".dup.force_encoding("Windows-31J")
g = "\x81\x7cb|\x81\x7c|".dup.force_encoding("GBK")
w = "a\nb\nc".encode("UTF-16LE")
[["Shift_JIS", s, "b"], ["Windows-31J", o, "b"], ["two bytes", o, "xb"], ["GBK", g, "|"],
 ["a character", s, "\x83\x62".dup.force_encoding("Shift_JIS")],
 ["UTF-16", w, "\n".encode("UTF-16LE")], ["UTF-16 letter", w, "b".encode("UTF-16LE")],
 ["UTF-8 beside", s, "\u3042"], ["UTF-16 beside", w, "\n"], ["text", "\u3042b\u3042", "\u3042"]].each do |name, r, sep|
  t("#{name} lines") { r.lines(sep) }
  t("#{name} lines chomp") { r.lines(sep, chomp: true) }
  t("#{name} each_line") { a = []; r.each_line(sep) { |l| a << l }; a }
  t("#{name} each_line Enumerator") { r.each_line(sep).to_a }
  t("#{name} chomp") { r.chomp(sep) }
  t("#{name} chomp!") { r.dup.chomp!(sep) }
  t("#{name} delete_suffix") { r.delete_suffix(sep) }
  t("#{name} delete_suffix!") { r.dup.delete_suffix!(sep) }
  t("#{name} delete_prefix") { r.delete_prefix(sep) }
  t("#{name} end_with?") { r.end_with?(sep) }
  t("#{name} start_with?") { r.start_with?(sep) }
  t("#{name} split") { r.split(sep) }
  t("#{name} split -1") { r.split(sep, -1) }
  t("#{name} split 2") { r.split(sep, 2) }
  t("#{name} split block") { a = []; r.split(sep) { |x| a << x }; a }
  t("#{name} partition") { r.partition(sep) }
  t("#{name} rpartition") { r.rpartition(sep) }
  t("#{name} index") { r.index(sep) }
  t("#{name} index 1") { r.index(sep, 1) }
  t("#{name} rindex") { r.rindex(sep) }
  t("#{name} byterindex") { r.byterindex(sep) }
  t("#{name} include?") { r.include?(sep) }
  t("#{name} sub") { r.sub(sep, sep) }
  t("#{name} gsub block") { r.gsub(sep) { |m| m + m } }
  t("#{name} []") { r[sep] }
end

# the lines keep the encoding, and the default separator is the encoding's own
p s.lines("b").map(&:encoding).uniq
p w.lines, w.lines(chomp: true), w.each_line.to_a
p "a\r\n".encode("UTF-16LE").chomp
p "\x83\x62\n\n\nb".dup.force_encoding("Shift_JIS").lines("")

# holders
class Doc
  attr_reader :body
  def initialize(body) = @body = body
  def rows(sep) = @body.lines(sep)
end
p Doc.new(s).rows("b"), Doc.new(s.dup.freeze).body.split("b")
p [1, s][1].lines("b")

# (broken bytes as the separator of a text)
p "\u3042b\u3042".lines("\x82"), "\u3042b\u3042".lines("\x81")
