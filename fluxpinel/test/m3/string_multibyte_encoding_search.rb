# A String in Shift_JIS is searched by its characters: the byte "b" ends the
# character "\x83b" there, and is found only where it stands for itself. The
# searches run in a loop, as a call that runs often takes a path of its own.
one = "\x83b".dup.force_encoding("Shift_JIS")
two = "\x83bb".dup.force_encoding("Shift_JIS")
euc = "\xA4\xA2b".dup.force_encoding("EUC-JP")
def match_all(list) = list.map { |s| [s.match?(/b/), /b/.match?(s), s =~ /b/] }
r = nil
200.times { r = match_all([one, two, euc, "ab"]) }
p r
out = []
two.scan(/b/) { |m| out << [m, m.encoding.to_s] }
two.scan("b") { |m| out << [m, m.encoding.to_s] }
p out
p two.gsub(/b/) { "-" }.bytes, two.gsub("b") { "-" }.bytes, two.sub(/b/) { "-" }.bytes
# the pattern keeps the encoding of the String it comes from
b = "a\xFFb\xFF".b
p b.scan("\xFF".b).size, b.gsub("\xFF".b) { "-" }, b.sub("\xFF".b) { "-" }.bytes
begin
  "aé".b.gsub("é") { "x" }
rescue Encoding::CompatibilityError => e
  p e.class
end
begin
  "aé".scan("\xC3")
rescue RegexpError => e
  p e.class
end
p "é".b.grapheme_clusters.size, "e\u0301x\r\n".grapheme_clusters.map(&:size), one.grapheme_clusters.size
