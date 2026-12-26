# Decorators among the steps a converter is made from: each is a step of its
# own over the bytes of the one before it, so their order counts, and so does
# naming one twice.
def t(l)
  r = begin
    yield
  rescue Exception => e
    [e.class, e.message]
  end
  puts "#{l}: #{r.inspect}"
end
C = Encoding::Converter
def whole(c, src) = [c.convpath, c.convert(src).b, c.finish.b]
def stopped(c, src)
  s = src.dup
  d = +""
  a = [c.primitive_convert(s, d), s.dup, d.b, c.primitive_errinfo, c.putback]
  a << c.primitive_convert(s, d) << s << d.b
end
def inserted(c, s = "x\n&", src = "a\n&") = [c.convert(src).b, c.insert_output(s), c.convert(src).b, c.finish.b]
def bytewise(c, src, **opts)
  r = []
  20.times do
    d = +""
    x = c.primitive_convert(src, d, 0, opts.empty? ? 1 : nil, **opts)
    r << [x, d.b, src.b]
    break if x == :finished
  end
  r
end
t("twice") { whole(C.new(["xml_text_escape", "xml_text_escape"]), "&") }
t("text of attr") { whole(C.new(["xml_attr_content_escape", "xml_text_escape", "crlf_newline"]), "&\"\n") }
t("crlf universal") { whole(C.new(["crlf_newline", "universal_newline"]), "a\nb\r\n") }
t("universal crlf") { whole(C.new(["universal_newline", "crlf_newline"]), "a\nb\r\nc\r") }
t("cr crlf") { whole(C.new(["cr_newline", "crlf_newline"]), "a\nb\r\n") }
t("lf") { whole(C.new(["lf_newline", "lf_newline"]), "a\nb\r\nc\r") }
t("quote text") { whole(C.new(["xml_attr_quote", "xml_text_escape"]), "a&") }
t("quote content") { whole(C.new(["xml_attr_quote", "xml_attr_content_escape"]), "a&") }
t("content quote") { whole(C.new(["xml_attr_content_escape", "xml_attr_quote"]), "a&") }
t("quote quote") { whole(C.new(["xml_attr_quote", "xml_attr_quote"]), "a") }
t("behind utf-16") { whole(C.new([["UTF-8", "UTF-16LE"], "crlf_newline"]), "a\nb") }
t("quote behind utf-16") { whole(C.new([["UTF-8", "UTF-16LE"], "xml_attr_quote"]), "a\nb") }
t("between utf-16") { whole(C.new([["UTF-8", "UTF-16LE"], "xml_text_escape", ["UTF-16LE", "UTF-8"]]), "a\nb") }
t("behind jis") { whole(C.new([["UTF-8", "ISO-2022-JP"], "crlf_newline"]), "a\n\u3042\n") }
t("before utf-16") { whole(C.new(["universal_newline", ["UTF-8", "UTF-16LE"]]), "a\r\nb\r") }
t("deep") { whole(C.new(["xml_text_escape", ["UTF-8", "US-ASCII"], "crlf_newline", ["US-ASCII", "UTF-16BE"], "universal_newline"]), "&\n") }
t("other bytes") { C.new(["xml_text_escape", "crlf_newline"]).convert("a\0<\n\xFF\0".b) }
t("many") { c = C.new(["xml_text_escape", "crlf_newline", ["UTF-8", "UTF-16BE"]]); r = c.convert("a<\u3042\n" * 5000) << c.finish; [r.bytesize, r.sum] }
t("empty") { C.new(["xml_attr_quote", "xml_attr_content_escape"]).finish }
t("no such") { C.new(["xml_text_escape", "foo"]) }
t("undef before") { stopped(C.new(["xml_text_escape", ["UTF-8", "US-ASCII"]]), "a&\u3042&") }
t("undef behind") { stopped(C.new([["UTF-8", "US-ASCII"], "xml_text_escape"]), "a&\u3042&") }
t("invalid before") { stopped(C.new(["crlf_newline", ["UTF-8", "US-ASCII"]]), "a&\xE3b\nb") }
t("invalid behind") { stopped(C.new([["UTF-8", "US-ASCII"], "crlf_newline"]), "a&\xE3b\nb") }
t("cut") { stopped(C.new(["crlf_newline", ["UTF-8", "EUC-JP"]]), "a\n\xE3") }
t("message") { C.new(["xml_text_escape", ["UTF-8", "US-ASCII"], "crlf_newline", ["US-ASCII", "UTF-16BE"]]).convert("&\u3042") }
t("in parts") { c = C.new(["crlf_newline", ["UTF-8", "EUC-JP"]]); [c.convert("\xE3"), c.convert("\x81"), c.convert("\x82\n").b, c.finish] }
t("insert behind") { inserted(C.new([["UTF-8", "EUC-JP"], "crlf_newline"])) }
t("insert before") { inserted(C.new(["crlf_newline", ["UTF-8", "EUC-JP"]])) }
t("insert utf-16") { inserted(C.new(["crlf_newline", ["UTF-8", "UTF-16LE"]])) }
t("insert behind utf-16") { inserted(C.new([["UTF-8", "UTF-16LE"], "crlf_newline"])) }
t("insert none") { inserted(C.new(["xml_text_escape", "crlf_newline"])) }
t("insert before jis") { inserted(C.new(["crlf_newline", ["UTF-8", "ISO-2022-JP"]]), "\u3042\n") }
t("insert behind jis") { inserted(C.new([["UTF-8", "ISO-2022-JP"], "crlf_newline"]), "b\n") }
t("insert quote first") { c = C.new(["xml_attr_quote"]); [c.insert_output("&\n"), c.convert("a").b, c.finish.b] }
t("ended quote first") { c = C.new(["xml_attr_quote"]); d = +""; c.finish; c.insert_output("&\n"); [c.primitive_convert(+"", d), d.b] }
t("insert quote then crlf") { c = C.new(["xml_attr_quote", "crlf_newline"]); [c.insert_output("&\n"), c.convert("a").b, c.finish.b] }
t("ended quote then crlf") { c = C.new(["xml_attr_quote", "crlf_newline"]); d = +""; c.finish; c.insert_output("&\n"); [c.primitive_convert(+"", d), d.b] }
t("insert quote then euc") { c = C.new(["xml_attr_quote", ["UTF-8", "EUC-JP"]]); [c.insert_output("&\n"), c.convert("a").b, c.finish.b] }
t("ended quote then euc") { c = C.new(["xml_attr_quote", ["UTF-8", "EUC-JP"]]); d = +""; c.finish; c.insert_output("&\n"); [c.primitive_convert(+"", d), d.b] }
t("insert quote then utf-16") { c = C.new(["xml_attr_quote", ["UTF-8", "UTF-16LE"]]); [c.insert_output("&\n"), c.convert("a").b, c.finish.b] }
t("ended quote then utf-16") { c = C.new(["xml_attr_quote", ["UTF-8", "UTF-16LE"]]); d = +""; c.finish; c.insert_output("&\n"); [c.primitive_convert(+"", d), d.b] }
t("insert quote last") { c = C.new([["UTF-8", "UTF-16LE"], "xml_attr_quote"]); [c.insert_output("&\n"), c.convert("a").b, c.finish.b] }
t("ended quote last") { c = C.new([["UTF-8", "UTF-16LE"], "xml_attr_quote"]); d = +""; c.finish; c.insert_output("&\n"); [c.primitive_convert(+"", d), d.b] }
t("insert quote twice") { c = C.new(["xml_attr_quote", "xml_attr_quote"]); [c.insert_output("&\n"), c.convert("a").b, c.finish.b] }
t("ended quote twice") { c = C.new(["xml_attr_quote", "xml_attr_quote"]); d = +""; c.finish; c.insert_output("&\n"); [c.primitive_convert(+"", d), d.b] }
t("insert held") { c = C.new(["universal_newline", "crlf_newline"]); [c.convert("a\r"), c.insert_output("X\n"), c.convert("\nb\r"), c.insert_output("Y"), c.finish] }
t("bytewise") { bytewise(C.new(["universal_newline", "crlf_newline"]), +"a\r\n\nb\r") }
t("bytewise utf-16") { bytewise(C.new([["UTF-8", "UTF-16LE"], "crlf_newline"]), +"a\nb") }
t("bytewise text") { bytewise(C.new(["xml_text_escape", "xml_text_escape", ["UTF-8", "UTF-16LE"]]), +"a&\u3042") }
t("after output") { bytewise(C.new(["crlf_newline", ["UTF-8", "EUC-JP"]]), +"a\nbc", after_output: true) }
t("readers") { c = C.new(["xml_text_escape", ["UTF-8", "US-ASCII"], "crlf_newline"]); [c, c.source_encoding, c.destination_encoding, c.replacement, c.convpath] }
t("readers none") { c = C.new(["xml_text_escape", "crlf_newline"]); [c, c.source_encoding, c.destination_encoding, c.replacement, c.convert("\u3042&").encoding] }
t("equal") do
  a = [["crlf_newline", ["UTF-8", "EUC-JP"]], [["UTF-8", "EUC-JP"], "crlf_newline"], [["UTF-8", "EUC-JP"]], ["crlf_newline"], ["crlf_newline", "crlf_newline"], ["crlf_newline", "cr_newline"], ["cr_newline", "crlf_newline"]]
  a.map { |x| a.map { |y| C.new(x) == C.new(y) ? 1 : 0 }.join }
end
