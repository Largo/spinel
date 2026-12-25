# spinel: share
# The multibyte encodings of East Asia and the ones past ISO-8859: both ways,
# valid_encoding?, inspect, scrub, and a name that lasts through the copies.
def show(label)
  v = yield
  puts "#{label}: #{v.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end
ja = "\u65e5\u672c\u8a9e\u30c6\u30ad\u30b9\u30c8 abc"
%w[Shift_JIS EUC-JP Windows-31J CP932 eucJP-ms CP51932 EUC-KR CP949 GBK GB2312 GB18030 Big5 Big5-HKSCS CP950 UTF-16 UTF-16LE UTF-32BE].each do |en|
  src = en =~ /KR|949/ ? "\ud55c\uad6d\uc5b4 abc" : en =~ /GB|Big|950/ ? "\u4e2d\u6587 abc" : ja
  show("#{en} bytes") { src.encode(en).bytes }
  show("#{en} enc") { src.encode(en).encoding }
  show("#{en} back") { src.encode(en).encode("UTF-8") == src }
  show("#{en} valid") { src.encode(en).valid_encoding? }
  show("#{en} inspect") { src.encode(en) }
  show("#{en} length") { src.encode(en).length }
  show("#{en} bytesize") { src.encode(en).bytesize }
end
show("sjis invalid valid?") { "\x82".b.force_encoding("Shift_JIS").valid_encoding? }
show("sjis invalid encode") { "a\x82".b.force_encoding("Shift_JIS").encode("UTF-8") }
show("sjis invalid mid") { "a\x82\x20b".b.force_encoding("Shift_JIS").encode("UTF-8") }
show("sjis replace") { "a\x82\x20b".b.force_encoding("Shift_JIS").encode("UTF-8", invalid: :replace) }
show("sjis scrub") { "a\x82\x20b".b.force_encoding("Shift_JIS").scrub("?").bytes }
show("utf16 valid?") { "\x00\xD8".b.force_encoding("UTF-16LE").valid_encoding? }
show("utf16 odd valid?") { "a\x00b".b.force_encoding("UTF-16LE").valid_encoding? }
show("latin1 scrub") { "a\xE9".b.force_encoding("ISO-8859-1").scrub.bytes }
show("ascii valid") { "a\xE9".b.force_encoding("US-ASCII").valid_encoding? }
show("sjis to eucjp") { "\u3042".encode("Shift_JIS").encode("EUC-JP").bytes }
show("gb18030 4byte") { "\u{1F600}\u00e9".encode("GB18030").bytes }
show("gb18030 back") { "\u{1F600}\u00e9".encode("GB18030").encode("UTF-8") }
show("big5 undef") { "\u3042\u00e9".encode("Big5") }
show("euc-kr undef") { "\u00e9".encode("EUC-KR", undef: :replace).bytes }
show("ibm037") { "Hello".encode("IBM037").bytes }
show("ibm037 back") { "Hello".encode("IBM037").encode("UTF-8") }
show("koi8") { "\u043f\u0440\u0438\u0432\u0435\u0442".encode("KOI8-R").bytes }
show("cp1251") { "\u043f\u0440\u0438\u0432\u0435\u0442".encode("Windows-1251").encode("KOI8-R").bytes }
show("macroman") { "caf\u00e9".encode("macRoman").bytes }
show("cp437") { "\u2591\u00e9".encode("IBM437").bytes }
show("tis620") { "\u0e01".encode("TIS-620").bytes }
show("find") { Encoding.find("sjis") }
show("list has") { Encoding.list.include?(Encoding::Shift_JIS) }
show("dummy") { Encoding::UTF_16.dummy? }
show("ascii compat") { [Encoding::Shift_JIS.ascii_compatible?, Encoding::UTF_16LE.ascii_compatible?] }
show("eq") { "abc".encode("Shift_JIS") == "abc" }
show("eq2") { "\u3042".encode("Shift_JIS") == "\u3042" }
show("eq3") { "\u3042".encode("Shift_JIS") == "\u3042".encode("Shift_JIS") }
show("hash eq") { "\u3042".encode("Shift_JIS").hash == "\u3042".encode("Shift_JIS").hash }
show("b eq") { "\u3042".encode("Shift_JIS").b == "\x82\xA0".b }
show("unpack") { "\u3042".encode("UTF-16BE").unpack("n*") }
show("pack U") { [0x3042].pack("U").encode("UTF-16LE").bytes }
show("each_byte") { "\u00e9".encode("ISO-8859-1").each_byte.to_a }
show("chars latin1") { "h\u00e9".encode("ISO-8859-1").chars.map(&:bytes) }
show("length latin1") { "h\u00e9".encode("ISO-8859-1").length }
show("reverse latin1") { "h\u00e9".encode("ISO-8859-1").reverse.bytes }
show("index latin1") { "h\u00e9l".encode("ISO-8859-1").index("l") }
show("split latin1") { "a\u00e9,b".encode("ISO-8859-1").split(",").map(&:encoding) }
show("sub latin1") { "a\u00e9,b".encode("ISO-8859-1").sub(",", ";").encoding }
show("gsub re latin1") { "a\u00e9,b".encode("ISO-8859-1").gsub(/,/, ";").encoding }
show("ljust") { "\u00e9".encode("ISO-8859-1").ljust(3).encoding }
show("mul") { ("\u00e9".encode("ISO-8859-1") * 2).encoding }
show("freeze dup") { "\u00e9".encode("ISO-8859-1").freeze.dup.encoding }
show("frozen") { "\u00e9".encode("ISO-8859-1").freeze.encoding }
show("-@") { (-"\u00e9".encode("ISO-8859-1")).encoding }
show("to_sym") { "abc".encode("ISO-8859-1").to_sym }
show("array join") { ["\u00e9".encode("ISO-8859-1"), "b".encode("ISO-8859-1")].join(",").encoding }
show("marshal") { Marshal.load(Marshal.dump("\u00e9".encode("ISO-8859-1"))).encoding }
show("encode!") { s = +"h\u00e9"; s.encode!("ISO-8859-1"); [s.bytes, s.encoding] }
show("force!") { s = +"h\xE9"; s.force_encoding("ISO-8859-1"); s.encode!("UTF-8"); [s, s.encoding] }
show("String.new enc") { String.new("abc", encoding: "ISO-8859-1").encoding }
show("String.new enc2") { String.new(encoding: "Shift_JIS").encoding }
show("default") { "h\u00e9".encode.encoding }
show("unicode esc") { "\u00e9".encode("UTF-16LE").inspect }
show("ord") { "\u00e9".encode("ISO-8859-1").ord }
show("chr") { 233.chr("ISO-8859-1").bytes }
show("chr enc") { 233.chr("ISO-8859-1").encoding }
show("chr utf8") { 233.chr("UTF-8") }
show("int chr sjis") { 0x82A0.chr("Shift_JIS").bytes }
