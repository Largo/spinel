# What a converting handle keeps between reads: characters pushed back and
# not yet read again, the encodings #set_encoding gives it, a byte order
# mark, and encodings of more than one byte or with a state.
def show(label)
  v = yield
  puts "#{label}: #{v.inspect}#{v.is_a?(String) ? " " + v.encoding.to_s : ""}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end
require "tmpdir"
P = "#{Dir.tmpdir}/spinel_io_encoding_state_#{$$}_p"
Q = "#{Dir.tmpdir}/spinel_io_encoding_state_#{$$}_q"
R = "#{Dir.tmpdir}/spinel_io_encoding_state_#{$$}_r"
M = "r:ISO-8859-1:UTF-8"
File.binwrite(P, "caf\xE9\nna\xEFve\r\nlast")
def o(label, m = M, p = P)
  show(label) { File.open(p, m) { |f| yield f } }
end
%i[getbyte readbyte each_byte readpartial sysread read_nonblock read eof? pos seek pos= rewind ungetbyte gets getc read_all readlines pread sysseek].each do |m|
  o("pending #{m}") { |f| f.ungetc("\u00e4\u00f6"); case m
    when :readpartial, :sysread, :read_nonblock, :read then f.send(m, 3)
    when :seek, :pos=, :sysseek then f.send(m, 2); [f.pos, f.read]
    when :rewind then f.rewind; f.read
    when :each_byte then f.each_byte.first(2)
    when :ungetbyte then f.ungetbyte(65); f.read
    when :read_all then f.read
    when :pread then f.pread(3, 0)
    else f.send(m) end }
end
o("pos pending") { |f| f.read(1); f.ungetc("\u00e4"); [f.pos, f.eof?] }
o("set_enc clears") { |f| f.ungetc("\u00e4"); f.set_encoding("ISO-8859-1"); f.read }
o("set_enc", "r") { |f| f.set_encoding("ISO-8859-1:UTF-8"); [f.external_encoding, f.internal_encoding, f.gets] }
o("set_enc2", "r") { |f| f.set_encoding("ISO-8859-1", "UTF-8"); [f.external_encoding, f.internal_encoding, f.gets] }
o("set_enc consts", "r") { |f| f.set_encoding(Encoding::ISO_8859_1, Encoding::UTF_8); [f.external_encoding, f.internal_encoding, f.gets] }
o("set_enc ext", "r") { |f| f.set_encoding("ISO-8859-1"); [f.external_encoding, f.internal_encoding, f.gets] }
o("set_enc nil") { |f| f.set_encoding(nil); [f.external_encoding, f.internal_encoding] }
o("set_enc nil nil") { |f| f.set_encoding(nil, nil); [f.external_encoding, f.internal_encoding] }
o("set_enc nil int", "r") { |f| f.set_encoding(nil, "ISO-8859-1"); [f.external_encoding, f.internal_encoding, f.gets] }
o("set_enc bad", "r") { |f| f.set_encoding("nope"); [f.external_encoding, f.internal_encoding] }
o("set_enc bad int", "r") { |f| f.set_encoding("ISO-8859-1:nope"); [f.external_encoding, f.internal_encoding] }
o("set_enc opts", "r") { |f| f.set_encoding("ISO-8859-1:US-ASCII", undef: :replace); [f.gets, f.gets] }
o("set_enc utf16", "r") { |f| f.set_encoding("UTF-16LE"); f.external_encoding }
o("set_enc utf16 int", "r") { |f| f.set_encoding("UTF-16LE:UTF-8"); f.external_encoding }
o("set_enc ret", "r") { |f| f.set_encoding("ISO-8859-1").equal?(f) }
o("set_enc w", "w", Q) { |f| f.set_encoding("ISO-8859-1"); f.write("\u00e9"); f.set_encoding("UTF-8"); f.write("\u00e9"); f.set_encoding(nil); f.write("\u00e9") }
show("raw") { File.binread(Q) }
o("binmode") { |f| f.binmode; [f.external_encoding, f.internal_encoding, f.gets, f.binmode?] }
o("dup") { |f| g = f.dup; r = [g.external_encoding, g.internal_encoding, g.gets]; g.close; r }
o("reopen") { |f| f.reopen(P, "r:ISO-8859-1"); [f.external_encoding, f.internal_encoding, f.gets] }
o("reopen keep") { |f| f.reopen(P); [f.external_encoding, f.internal_encoding, f.gets] }
# BOM
B = "\xEF\xBB\xBF".b
{ "utf8" => B + "a\xC3\xA9".b, "utf16le" => "\xFF\xFEa\x00\xE9\x00".b, "utf16be" => "\xFE\xFF\x00a\x00\xE9".b, "utf32le" => "\xFF\xFE\x00\x00a\x00\x00\x00".b, "utf32be" => "\x00\x00\xFE\xFF\x00\x00\x00a".b, "none" => "a\xC3\xA9".b, "short" => "\xEF".b, "short2" => "\xEF\xBBa".b, "fe" => "\xFEa".b, "empty" => "".b }.each do |k, v|
  File.binwrite(R, v)
  o("bom #{k}", "r:BOM|UTF-8", R) { |f| [f.external_encoding, f.internal_encoding, f.pos, f.read] }
  o("bom latin #{k}", "rb:BOM|ISO-8859-1:UTF-8", R) { |f| [f.external_encoding, f.internal_encoding, f.pos, f.read] }
end
File.binwrite(R, B + "a\xC3\xA9\nb".b)
o("bom low", "r:bom|utf-8", R) { |f| [f.external_encoding, f.gets] }
o("bom utf16 ext", "rb:BOM|UTF-16LE:UTF-8", R) { |f| [f.external_encoding, f.gets] }
show("bom read") { File.read(R, encoding: "bom|utf-8") }
show("bom readlines") { File.readlines(R, encoding: "BOM|UTF-8") }
show("bom foreach") { File.foreach(R, encoding: "BOM|UTF-8").to_a }
show("bom mode") { File.read(R, mode: "r:BOM|UTF-8") }
o("bom w", "w:BOM|UTF-8", Q) { |f| f.write("a"); f.external_encoding }
show("bom w raw") { File.binread(Q) }
o("bom a+", "a+:BOM|UTF-8", R) { |f| [f.external_encoding, f.pos] }
o("bom setenc", "r", R) { |f| f.set_encoding("BOM|UTF-8"); [f.external_encoding, f.pos] }
o("setbybom", "rb", R) { |f| [f.set_encoding_by_bom, f.external_encoding, f.read] }
o("setbybom r", "r", R) { |f| f.set_encoding_by_bom }
o("setbybom enc", "rb:UTF-8", R) { |f| f.set_encoding_by_bom }
o("setbybom int", "rb:UTF-8:ISO-8859-1", R) { |f| f.set_encoding_by_bom }
o("setbybom none", "rb", P) { |f| [f.set_encoding_by_bom, f.external_encoding] }
# errors in a read
File.binwrite(R, "ab\xFFcd\nef\xC3\ngh")
E1 = "rb:UTF-8:UTF-16LE"
o("bad gets", E1, R) { |f| [(f.gets rescue $!.message), f.pos, (f.gets rescue $!.message), f.pos, (f.gets rescue $!.message), (f.gets rescue $!.message), f.gets] }
o("bad read", E1, R) { |f| [(f.read rescue $!.message), f.pos, (f.read rescue $!.message), f.pos, f.read] }
o("bad getc", E1, R) { |f| 8.times.map { (f.getc rescue $!.message) } }
show("bad repl") { File.open(R, "rb", external_encoding: "UTF-8", internal_encoding: "ISO-8859-1", invalid: :replace) { |f| [f.gets, f.gets, f.gets] } }
show("undef repl") { File.open(R, "w") { |f| f.write("a\u3042b\nc") }; File.open(R, "r", external_encoding: "UTF-8", internal_encoding: "ISO-8859-1", undef: :replace, replace: "*") { |f| [f.gets, f.gets] } }
# utf-16 text
File.binwrite(R, "a\u00e9\r\nb\u4e00\n\nc\u{1f600}d".encode("UTF-16LE").b)
o("u16 gets", "rb:UTF-16LE:UTF-8", R) { |f| a = []; while l = f.gets; a << l << f.pos; end; a }
o("u16 gets ext", "rb:UTF-16LE", R) { |f| a = []; while l = f.gets; a << l << f.pos; end; a }
o("u16 chomp ext", "rb:UTF-16LE", R) { |f| f.each_line(chomp: true).to_a }
o("u16 getc ext", "rb:UTF-16LE", R) { |f| f.each_char.to_a }
o("u16 para ext", "rb:UTF-16LE", R) { |f| [f.gets(""), f.gets("")] }
o("u16 limit ext", "rb:UTF-16LE", R) { |f| [f.gets(3), f.gets(4)] }
o("u16 sep ext", "rb:UTF-16LE", R) { |f| f.gets("b") }
o("u16 read", "rb:UTF-16LE:UTF-8", R) { |f| f.read }
o("u16 para", "rb:UTF-16LE:UTF-8", R) { |f| [f.gets(""), f.gets("")] }
o("u16 limit", "rb:UTF-16LE:UTF-8", R) { |f| [f.gets(3), f.gets(4), f.gets(1)] }
File.binwrite(R, "a\u00e9\nb".encode("UTF-16").b)
o("u16 dummy", "rb:UTF-16", R) { |f| f.gets }
o("u16 dummy read", "rb:UTF-16", R) { |f| f.read }
File.binwrite(R, "a\u65e5\u672c\nb\u65e5".encode("ISO-2022-JP").b)
o("jis", "r:ISO-2022-JP:UTF-8", R) { |f| [f.gets, f.pos, f.gets, f.gets] }
File.binwrite(R, "\u65e5\u672c\u8868n\nb\u65e5".encode("Shift_JIS").b)
o("sjis", "r:Shift_JIS:UTF-8", R) { |f| [f.gets, f.pos, f.gets, f.gets] }
o("sjis ext", "r:Shift_JIS", R) { |f| [f.getc, f.gets, f.pos, f.gets, f.gets] }
o("sjis ext sep", "r:Shift_JIS", R) { |f| [f.gets("\\"), f.gets(2)] }
o("sjis ext lim", "r:Shift_JIS", R) { |f| [f.gets(1), f.gets(3)] }
o("sjis ungetc", "r:Shift_JIS", R) { |f| f.ungetc("\u8868".encode("Shift_JIS")); f.getc }
[P, Q, R].each { |f| File.delete(f) if File.exist?(f) }
