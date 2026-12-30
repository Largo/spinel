# gsub and sub with a block append what follows the last match in the
# subject's own encoding. A subject or a block value in an encoding past
# UTF-8 and BINARY is bytes that carry a name: the tail was joined by its
# bytes alone, so ISO-8859-1 text beside binary bytes came out as one String
# where the two cannot be joined.
def t(label)
  r = yield
  puts "#{label}: #{r.inspect} #{r.encoding} #{r.valid_encoding?}"
rescue Encoding::CompatibilityError => e
  puts "#{label}: #{e.message}"
end

latin = "b\xE9".dup.force_encoding("ISO-8859-1")
latin_ascii = "abc".dup.force_encoding("ISO-8859-1")
e_acute = "\xE9".dup.force_encoding("ISO-8859-1")
bytes = "abc\xFF".b
ascii_bytes = "abc".b
text = "abcé"
high = "\xFE".b

[["latin", latin], ["latin ascii", latin_ascii], ["bytes", bytes], ["ascii bytes", ascii_bytes], ["text", text]].each do |sn, s|
  [["latin", e_acute], ["bytes", high], ["text", "é"], ["ascii", "Z"], ["ascii bytes", "Z".b], ["empty", ""]].each do |vn, v|
    t("#{sn} gsub #{vn}") { s.gsub("b") { |m| v } }
    t("#{sn} sub #{vn}") { s.sub("b") { |m| v } }
    t("#{sn} gsub re #{vn}") { s.gsub(/b/) { |m| v } }
    t("#{sn} sub re #{vn}") { s.sub(/b/) { |m| v } }
    t("#{sn} gsub! #{vn}") { c = s.dup; c.gsub!("b") { |m| v }; c }
    t("#{sn} sub! #{vn}") { c = s.dup; c.sub!(/b/) { |m| v }; c }
    t("#{sn} miss #{vn}") { s.gsub("zz") { |m| v } }
  end
end

# a tail longer than the buffer inside the String's object
long = ("b" + "x" * 200 + "\xE9").dup.force_encoding("ISO-8859-1")
t("long latin") { long.gsub("b") { "é" } }
t("long bytes") { long.sub("b") { high } }
r = long.gsub("b") { e_acute }
p r.size, r.encoding, r.end_with?(e_acute)
