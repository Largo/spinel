# A String pattern of gsub or sub with a block matches whole characters. In
# UTF-16, Shift_JIS and the other encodings whose characters are not single
# bytes, the pattern's bytes can also lie across two characters or inside one,
# and a match was taken there. The pattern must be compatible with the
# subject too.
def t(label)
  r = yield
  puts "#{label}: #{r.inspect} #{r.encoding} #{r.valid_encoding?}"
rescue Encoding::CompatibilityError => e
  puts "#{label}: #{e.message}"
end

def all(label, s, pat)
  t("#{label} gsub") { s.gsub(pat) { |m| m + m } }
  t("#{label} sub") { s.sub(pat) { |m| m + m } }
  t("#{label} gsub!") { c = s.dup; c.gsub!(pat) { |m| "" }; c }
  t("#{label} sub!") { c = s.dup; c.sub!(pat) { |m| "" }; c }
  mixed = [pat, 1].first
  t("#{label} mixed") { s.gsub(mixed) { |m| m + m } }
  turns = 0
  s.gsub(pat) { |m| turns += 1; m }
  puts "#{label}: #{turns} turns"
rescue Encoding::CompatibilityError
  puts "#{label}: no turns"
end

# "\u6100" is the bytes 00 61, so the bytes of "a" lie across two characters
wide = "\u6100\u6200a".encode("UTF-16LE")
all("utf-16le", wide, "a".encode("UTF-16LE"))
all("utf-16le absent", wide, "b".encode("UTF-16LE"))
all("utf-16be", "\u0061\u6100\u6261".encode("UTF-16BE"), "a".encode("UTF-16BE"))
all("utf-32le", "ab\u3042b".encode("UTF-32LE"), "b".encode("UTF-32LE"))

# the second byte of this Shift_JIS character is an ASCII "b"
sjis = "\x83\x62b\x83\x62".dup.force_encoding("Shift_JIS")
all("shift_jis ascii", sjis, "b")
all("shift_jis char", sjis, "\x83\x62".dup.force_encoding("Shift_JIS"))
# A4 A2 A2 A4: the bytes of the pattern A2 A2 lie across two characters
eucjp = "\xA4\xA2\xA2\xA4b\xA2\xA2".dup.force_encoding("EUC-JP")
all("euc-jp", eucjp, "\xA2\xA2".dup.force_encoding("EUC-JP"))
all("euc-jp ascii", eucjp, "b")

# not compatible
all("utf-16le and text", wide, "a")
all("text and utf-16le", "abc", "b".encode("UTF-16LE"))
all("euc-jp and text", eucjp, "\u3042")
all("latin and bytes", "a\xE9".dup.force_encoding("ISO-8859-1"), "\xE9".b)
# a character a byte, and text, search as before
all("latin", "a\xE9a\xE9".dup.force_encoding("ISO-8859-1"), "\xE9".dup.force_encoding("ISO-8859-1"))
all("text", "a\u00e9b\u00e9", "\u00e9")
all("bytes", "a\xE9\0b".b, "\0b".b)
long = ("\u6100" * 3000 + "a").encode("UTF-16LE")
r = long.gsub("a".encode("UTF-16LE")) { |m| m + m }
p r.size, r.bytesize, r.valid_encoding?
