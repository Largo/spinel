# spinel: share
# The Japanese encodings that switch sets with escape sequences (mail), the
# direct conversions between the Japanese encodings, and UTF8-MAC (file names).
def show(label)
  v = yield
  puts "#{label}: #{v.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end
ja = "\u65e5\u672c abc \u30c6\u30ad"
%w[ISO-2022-JP CP50220 CP50221 stateless-ISO-2022-JP].each do |en|
  show("#{en} bytes") { ja.encode(en).b }
  show("#{en} back") { ja.encode(en).encode("UTF-8") == ja }
  show("#{en} enc") { ja.encode(en).encoding }
  show("#{en} half width") { "\uff76\uff9e\uff8a\uff9f\uff71".encode(en).b }
  show("#{en} accent") { "\u00e9".encode(en) }
  show("#{en} accent out") { "a\u00e9\u65e5".encode(en, undef: :replace).b }
  show("#{en} xml") { "a\u00e9<\u65e5".encode(en, xml: :text).b }
  show("#{en} newline") { "\u65e5\n\u672c\n".encode(en, crlf_newline: true).b }
end
mail = "\e$BF|K\\\e(B abc \e(Jx\e(B".b
show("mail") { mail.dup.force_encoding("ISO-2022-JP").encode("UTF-8") }
show("mail sjis") { mail.dup.force_encoding("ISO-2022-JP").encode("Shift_JIS").b }
show("mail euc") { mail.dup.force_encoding("ISO-2022-JP").encode("EUC-JP").b }
show("mail cut") { "\e$BF|K".b.force_encoding("ISO-2022-JP").encode("UTF-8") }
show("mail cut out") { "\e$BF|K".b.force_encoding("ISO-2022-JP").encode("UTF-8", invalid: :replace) }
show("mail 1978") { "\e$@F|K\\\e(B".b.force_encoding("ISO-2022-JP").encode("UTF-8") }
show("mail escape") { "a\e$Zb".b.force_encoding("ISO-2022-JP").encode("UTF-8") }
show("mail high") { "a\xE9b".b.force_encoding("ISO-2022-JP").encode("UTF-8", invalid: :replace) }
show("kana") { "\e(I61\e(B".b.force_encoding("CP50221").encode("UTF-8") }
show("kana mail") { "\e(I61\e(B".b.force_encoding("ISO-2022-JP").encode("UTF-8") }
sjis = "\u65e5\u672c\uff71".encode("Shift_JIS")
show("sjis euc") { sjis.encode("EUC-JP").b }
show("euc sjis") { sjis.encode("EUC-JP").encode("Shift_JIS") == sjis }
show("euc three bytes") { "\x8F\xB0\xA1".b.force_encoding("EUC-JP").encode("Shift_JIS") }
show("sjis broken") { "a\x93".b.force_encoding("Shift_JIS").encode("EUC-JP") }
show("dummy") { ja.encode("ISO-2022-JP").valid_encoding? }
mac = "e\u0301a\u0308\u0323 \u30cf\u309a \u1112\u1161\u11ab".b.force_encoding("UTF8-MAC")
show("mac") { mac.encode("UTF-8").codepoints }
show("mac latin1") { "e\u0301".dup.force_encoding("UTF8-MAC").encode("ISO-8859-1").b }
show("mac cut") { "e\xCC".b.force_encoding("UTF8-MAC").encode("UTF-8") }
show("mac cut out") { "\xCCe".b.force_encoding("UTF8-MAC").encode("UTF-8", invalid: :replace) }
show("to mac") { "\u00e9".encode("UTF8-MAC") }
