# #primitive_convert of the converter class: every way it stops, the source
# it leaves and the output it makes under a size limit, what an error reads
# again, and the output a program inserts.
def t(l)
  r = begin
    yield
  rescue Exception => e
    [e.class, e.message]
  end
  puts "#{l}: #{r.inspect}"
end
C = Encoding::Converter
def pc(from, to, src, *a, **k)
  c = C.new(from, to, **k)
  s = src.dup
  d = +""
  out = []
  20.times do
    r = c.primitive_convert(s, d, *a)
    out << [r, s.b, d.b, c.primitive_errinfo]
    break if r == :finished || r == :source_buffer_empty
  end
  out
end
t("last") { c = C.new("UTF-8", "ISO-8859-1"); a = c.last_error; (c.convert("a\u3042b") rescue 0); b = c.last_error; [a, b, c.last_error, c.primitive_errinfo] }
t("last2") { c = C.new("UTF-8", "ISO-8859-1"); r = c.primitive_convert(+"\xf1abcd", d = +""); [r, d, c.last_error, c.last_error.class, c.primitive_errinfo] }
t("basic") { pc("UTF-8", "UTF-16LE", "pi") }
t("size1") { pc("UTF-8", "UTF-16BE", "\u{10000}a", nil, 1) }
t("size3") { pc("UTF-8", "UTF-16BE", "\u{10000}a", nil, 3) }
t("size10") { pc("UTF-8", "EUC-JP", "a\u3042\u3044b", nil, 2) }
t("off") { pc("UTF-8", "EUC-JP", "a\u3042", 0, 100) }
t("off2") { c = C.new("UTF-8", "EUC-JP"); d = +"xyz"; [c.primitive_convert(+"\u3042", d, 1, 10), d.b] }
t("off neg") { c = C.new("UTF-8", "EUC-JP"); d = +"xyz"; [c.primitive_convert(+"\u3042", d, -1, 10), d.b] }
t("off big") { c = C.new("UTF-8", "EUC-JP"); d = +"xyz"; [c.primitive_convert(+"\u3042", d, 5, 10), d.b] }
t("size neg") { c = C.new("UTF-8", "EUC-JP"); d = +"xyz"; [c.primitive_convert(+"\u3042", d, 0, -1), d.b] }
t("append") { c = C.new("UTF-8", "EUC-JP"); d = +"xyz"; [c.primitive_convert(+"\u3042", d), d.b] }
t("inval") { pc("EUC-JP", "UTF-8", "a\xffb\xa1c".b) }
t("incompl") { pc("EUC-JP", "UTF-8", "a\xa4".b) }
t("undef") { pc("UTF-8", "ISO-8859-1", "a\u3042b") }
t("partial") { c = C.new("EUC-JP", "UTF-8"); d = +""; s = +"\xa4"; a = c.primitive_convert(s, d, nil, nil, C::PARTIAL_INPUT); b = [a, d.dup, c.primitive_errinfo]; s << "\xa2".b; [b, c.primitive_convert(s, d, nil, nil, partial_input: true), d, c.primitive_convert(s, d), d] }
t("partial2") { c = C.new("EUC-JP", "UTF-8"); d = +""; s = +"\xa4".b; a = c.primitive_convert(s, d, nil, nil, partial_input: true); [a, s, d, c.primitive_errinfo, c.primitive_convert(s, d), c.primitive_errinfo] }
t("after_output") { pc("UTF-8", "EUC-JP", "ab\u3042c", nil, nil, C::AFTER_OUTPUT) }
t("after_output kw") { c = C.new("UTF-8", "EUC-JP"); s = +"ab\u3042c"; d = +""; r = []; 6.times { r << [c.primitive_convert(s, d, nil, nil, after_output: true), s.dup, d.b] }; r }
t("nil src") { c = C.new("UTF-8", "ISO-2022-JP"); d = +""; a = c.primitive_convert(+"\u3042", d, nil, nil, partial_input: true); [a, d.b, c.primitive_convert(nil, d), d.b] }
t("empty src") { c = C.new("UTF-8", "ISO-2022-JP"); d = +""; [c.primitive_convert(+"", d), d.b, c.primitive_errinfo] }
t("again") { c = C.new("UTF-8", "ISO-2022-JP"); d = +""; [c.primitive_convert(+"a", d), c.primitive_convert(+"b", d), d.b] }
t("putback") { c = C.new("utf-16le", "iso-8859-1"); s = +"\x00\xd8\x61\x00"; d = +""; a = c.primitive_convert(s, d); e = c.primitive_errinfo; [a, e, c.putback, c.putback, c.primitive_convert(s, d), d] }
t("putback n") { c = C.new("utf-16le", "iso-8859-1"); s = +"\x00\xd8\x61\x00"; d = +""; a = c.primitive_convert(s, d); [c.putback(1).b, c.putback(5).b, c.putback.encoding] }
t("insert") { c = C.new("utf-8", "iso-8859-1"); s = +"HIRAGANA LETTER A is \u{3042}."; d = +""; a = c.primitive_convert(s, d); x = [a, d.dup, s]; c.insert_output("?"); x << c.primitive_convert(s, d) << d }
t("insert bad") { c = C.new("utf-8", "iso-8859-1"); c.insert_output("\u3042") }
t("insert broken") { c = C.new("utf-16be", "utf-8"); [c.insert_output("\xFF"), c.convert("\x00a".b), (C.new("utf-8", "euc-jp").insert_output("\xFF") rescue [$!.class, $!.message]), (C.new("utf-8", "utf-16le").insert_output("\x00".b.force_encoding("utf-16le")) rescue [$!.class, $!.message])] }
t("insert broken own") { c = C.new("utf-8", "euc-jp"); [c.insert_output("\xFF".dup.force_encoding("euc-jp")), c.convert("a").b] }
t("insert val") { c = C.new("utf-8", "euc-jp"); r = c.insert_output("\u3042"); d = +""; [r, c.primitive_convert(+"a", d), d.b] }
t("insert jis") { c = C.new("utf-8", "iso-2022-jp"); d = +""; a = c.primitive_convert(+"\u3042\u{1F600}\u3044", d); r = [a, d.b]; s = +"\u3044"; c.insert_output("?"); r << c.primitive_convert(s, d) << d.b }
t("errinfo fresh") { c = C.new("utf-8", "euc-jp"); c.primitive_errinfo }
t("errinfo after convert") { c = C.new("utf-8", "euc-jp"); c.convert("a"); a = c.primitive_errinfo; c.finish; [a, c.primitive_errinfo] }
t("multi inval") { pc("EUC-JP", "ISO-8859-1", "a\xa4\xa2\xffb\xc3".b) }
t("frozen dst") { C.new("utf-8", "euc-jp").primitive_convert(+"a", "x".freeze) }
t("frozen src") { d = +""; [C.new("utf-8", "euc-jp").primitive_convert("a".freeze, d), d] }
t("bad opt") { C.new("utf-8", "euc-jp").primitive_convert(+"a", +"", nil, nil, 1.5) }
t("src class") { C.new("utf-8", "euc-jp").primitive_convert(1, +"") }
t("into itself") { c = C.new("utf-8", "utf-16be"); s = +"abc"; a = (c.primitive_convert(s, s) rescue [$!.class, $!.message]); [a, s, s.encoding, c.convert("a").b] }
t("into itself frozen") { s = "abc".freeze; C.new("utf-8", "utf-16be").primitive_convert(s, s) }
t("dst class") { C.new("utf-8", "euc-jp").primitive_convert(+"", nil) }
t("convert then prim") { c = C.new("utf-8", "euc-jp"); a = c.convert("\xE3"); d = +""; [a, c.primitive_convert(+"\x81\x82", d), d.b] }
t("nl") { pc("UTF-8", "EUC-JP", "a\r\nb\rc\r", universal_newline: true) }
t("crlf") { pc("UTF-8", "UTF-16LE", "a\nb", crlf_newline: true) }
t("crlf small") { pc("UTF-8", "UTF-16LE", "a\nb", nil, 2, crlf_newline: true) }
t("conv err") { c = C.new("ISO-2022-JP", "ISO-8859-1"); (c.convert("\e$B$\"\e(B") rescue [$!.class, $!.message, $!.error_char, $!.source_encoding_name, $!.destination_encoding_name, $!.source_encoding, c.primitive_errinfo]) }
t("convert undef out") { c = C.new("UTF-8", "ISO-8859-1"); (c.convert("abc\u3042def") rescue 0); d = +""; [c.primitive_convert(+"x", d), d] }
t("after multi") { c = C.new("ISO-2022-JP", "UTF-16LE"); s = +"\e$B$\"\e(Ba"; d = +""; r = []; 5.times { r << [c.primitive_convert(s, d, nil, nil, C::AFTER_OUTPUT), s.dup, d.b] }; r }
t("after with limit") { c = C.new("UTF-8", "UTF-16LE"); s = +"ab"; d = +""; r = []; 8.times { r << [c.primitive_convert(s, d, nil, 1, C::AFTER_OUTPUT), s.dup, d.b] }; r }
t("hash flags") { C.new("UTF-8", "EUC-JP").primitive_convert(+"a", +"", nil, nil, { partial_input: true }) }
t("kw unknown") { C.new("UTF-8", "EUC-JP").primitive_convert(+"a", +"", nil, nil, foo: true) }
t("argc1") { C.new("UTF-8", "EUC-JP").primitive_convert(+"a") }
t("argc6") { C.new("UTF-8", "EUC-JP").primitive_convert(+"a", +"", 1, 2, 3, 4) }
t("off no size") { c = C.new("UTF-8", "EUC-JP"); d = +"xyz"; [c.primitive_convert(+"a", d, 1), d] }
t("size0") { c = C.new("UTF-8", "EUC-JP"); d = +"xyz"; s = +"abc"; [c.primitive_convert(s, d, nil, 0), d, s] }
t("finished src") { c = C.new("UTF-8", "ISO-2022-JP"); d = +""; s = +"b"; [c.primitive_convert(+"a", d), c.primitive_convert(s, d), s, d.b] }
t("finished partial") { c = C.new("UTF-8", "ISO-2022-JP"); d = +""; s = +"b"; [c.primitive_convert(+"a", d), c.primitive_convert(s, d, nil, nil, C::PARTIAL_INPUT), s, d.b] }
t("last_error incompl") { c = C.new("EUC-JP", "UTF-8"); c.primitive_convert(+"\xa4", d = +""); e = c.last_error; [e, e.error_bytes, e.readagain_bytes, e.incomplete_input?, e.source_encoding, e.destination_encoding, e.source_encoding_name] }
t("last_error undef") { c = C.new("UTF-8", "ISO-8859-1"); c.primitive_convert(+"\u3042", d = +""); e = c.last_error; [e, e.error_char, e.source_encoding, e.destination_encoding, e.source_encoding_name, c.primitive_errinfo] }
t("errinfo enc") { c = C.new("EUC-JP", "ISO-8859-1"); c.primitive_convert(+"\xa4\xa2", d = +""); c.primitive_errinfo.map { |x| x.is_a?(String) ? [x, x.encoding, x.frozen?] : x } }
t("errinfo enc2") { c = C.new("EUC-JP", "ISO-8859-1"); c.primitive_convert(+"\xffb", d = +""); c.primitive_errinfo.map { |x| x.is_a?(String) ? [x, x.encoding] : x } }
t("putback after insert") { c = C.new("EUC-JP", "ISO-8859-1"); s = +"a\xa4b"; d = +""; a = c.primitive_convert(s, d); c.insert_output("?"); [a, c.putback, c.primitive_convert(s, d), d] }
t("putback in16") { c = C.new("EUC-JP", "UTF-16LE"); s = +"a\xa4b"; d = +""; a = c.primitive_convert(s, d); c.insert_output("?"); [a, c.putback, c.primitive_convert(s, d), d] }
t("insert no putback") { c = C.new("EUC-JP", "UTF-16LE"); s = +"a\xa4b"; d = +""; a = c.primitive_convert(s, d); c.insert_output("?"); [a, c.primitive_convert(s, d), d] }
t("putback args") { c = C.new("EUC-JP", "UTF-16LE"); [c.putback(0), c.putback(-1), (c.putback("x") rescue $!), (c.putback(nil))] }
t("putback argc") { C.new("EUC-JP", "UTF-16LE").putback(1, 2) }
t("insert nil") { C.new("EUC-JP", "UTF-16LE").insert_output(nil) }
t("insert finished") { c = C.new("UTF-8", "ISO-2022-JP"); c.finish; c.insert_output("x"); d = +""; [c.primitive_convert(+"", d), d, c.primitive_convert(+"", d), d] }
t("insert crlf") { c = C.new("UTF-8", "ISO-8859-1", crlf_newline: true); c.insert_output("x\n"); d = +""; [c.primitive_convert(+"a\n", d), d] }
t("insert crlf16") { c = C.new("UTF-8", "UTF-16LE", crlf_newline: true); c.insert_output("x\n"); d = +""; [c.primitive_convert(+"a\n", d), d] }
t("insert utf16 dummy") { c = C.new("UTF-8", "UTF-16"); c.insert_output("x"); d = +""; [c.primitive_convert(+"a", d), d.b] }
t("insert mid") { c = C.new("UTF-8", "UTF-16LE"); s = +"\u3042b"; d = +""; r = [c.primitive_convert(s, d, nil, 1)]; c.insert_output("x"); r << c.primitive_convert(s, d) << d.b }
# a CR held back stays held where nothing stands for the error behind it: what
# follows can be its LF
def held(c, src)
  s = src.dup
  d = +""
  r = []
  6.times { r << [c.primitive_convert(s, d), d.b, s.dup]; break if r[-1][0] == :finished }
  r
end
t("held cr invalid") { held(C.new("EUC-JP", "UTF-8", universal_newline: true, undef: :replace), "a\r\xFF\nb".b) }
t("held cr undef") { held(C.new("UTF-8", "EUC-JP", universal_newline: true, invalid: :replace), "a\r\u{1F600}\nb") }
t("held cr neither") { held(C.new("UTF-8", "EUC-JP", universal_newline: true), "a\r\u{1F600}\nb\r\xFFc") }
t("held cr again") { held(C.new("UTF-8", "EUC-JP", universal_newline: true), "\r\u{1F600}\u{1F600}\r\u{1F600}a") }
t("held cr jis") { held(C.new("UTF-8", "ISO-2022-JP", universal_newline: true), "\u3042\r\u{1F600}\n\u3042") }
t("held cr kana") { held(C.new("UTF-8", "CP50221", universal_newline: true), "\uFF76\r\u{1F600}\n\uFF9E") }
# a to_str that moves the converter on before its String goes in
class Mover
  def initialize(c) = @c = c
  def to_str
    @c.convert("a\r")
    "X"
  end
end
t("insert after to_str") { c = C.new("UTF-8", "US-ASCII", universal_newline: true); [c.insert_output(Mover.new(c)), c.convert("b"), c.finish] }
