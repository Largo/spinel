# #convert and #finish of the converter class: pieces of a text, a character
# split between two of them, errors, replacements and the decorators.
def t(l)
  r = begin
    yield
  rescue Exception => e
    [e.class, e.message]
  end
  puts "#{l}: #{r.inspect}"
end
C = Encoding::Converter
t("convert") { c = C.new("UTF-8", "EUC-JP"); s = c.convert("\u3042"); [s, s.encoding, c.finish, c.finish.encoding] }
t("convert part") { c = C.new("UTF-8", "EUC-JP"); [c.convert("\xE3"), c.convert("\x81\x82"), c.finish] }
t("convert part bad") { c = C.new("UTF-8", "EUC-JP"); [c.convert("\xE3"), c.finish] }
t("convert undef") { C.new("UTF-8", "ISO-8859-1").convert("a\u3042b") }
t("convert inval") { C.new("UTF-8", "ISO-8859-1").convert("a\xFFb") }
t("convert repl") { c = C.new("UTF-8", "ISO-8859-1", undef: :replace, invalid: :replace); [c.convert("a\u3042b\xFFc"), c.replacement] }
t("convert repl2") { c = C.new("UTF-8", "ISO-8859-1", undef: :replace, invalid: :replace, replace: "\u00e9"); [c.convert("a\u3042b\xFFc"), c.replacement, c.replacement.encoding] }
t("convert xml") { c = C.new("UTF-8", "US-ASCII", xml: :attr); [c.convert("a\"<\u3042b"), c.finish] }
t("convert xmltext") { c = C.new("UTF-8", "US-ASCII", xml: :text); [c.convert("a\"<\u3042b"), c.finish] }
t("convert jis") { c = C.new("UTF-8", "ISO-2022-JP"); [c.convert("\u3042"), c.convert("a"), c.convert("\u3042"), c.finish] }
t("convert wide") { c = C.new("UTF-8", "UTF-16"); [c.convert("\u3042"), c.convert("a"), c.finish] }
t("convert after finish") { c = C.new("UTF-8", "ISO-2022-JP"); [c.convert("\u3042"), c.finish, c.convert("\u3042"), c.finish] }
t("convert src enc") { c = C.new("UTF-8", "EUC-JP"); c.convert("\u3042".encode("Shift_JIS")) }
t("convert nil") { C.new("UTF-8", "EUC-JP").convert(nil) }
t("repl=") { c = C.new("UTF-8", "US-ASCII", undef: :replace); c.replacement = "<undef>"; [c.convert("a \u3042 b"), c.replacement] }
t("repl= bad") { c = C.new("UTF-8", "US-ASCII", undef: :replace); c.replacement = "\u3042" }
t("repl=2") { c = C.new("UTF-8", "EUC-JP", undef: :replace); c.replacement = "\u3042"; [c.replacement, c.replacement.encoding, c.convert("\u00e0\u{1F600}")] }
t("nl part") { c = C.new("UTF-8", "EUC-JP", universal_newline: true); [c.convert("a\r"), c.convert("\nb"), c.convert("\r"), c.finish] }
t("hex") { c = C.new("UTF-8", "US-ASCII", C::UNDEF_HEX_CHARREF); c.convert("a\u3042") }
t("after err") { c = C.new("UTF-8", "ISO-8859-1"); a = (c.convert("a\u3042b") rescue $!.class); [a, c.convert("c"), c.finish] }
t("after inval") { c = C.new("UTF-8", "ISO-8859-1"); a = (c.convert("a\xE3b") rescue [$!.class, $!.error_bytes, $!.readagain_bytes, $!.incomplete_input?]); [a, c.convert("c"), c.finish] }
t("finish err") { c = C.new("UTF-8", "ISO-8859-1"); c.convert("\xE3"); a = (c.finish rescue $!.message); [a, (c.finish rescue $!.message), c.last_error] }
t("nl part") { c = C.new("UTF-8", "UTF-16BE", universal_newline: true); [c.convert("a\r"), c.convert("\nb"), c.convert("\r"), c.convert("c\r"), c.finish] }
t("lf_newline") { c = C.new("UTF-8", "UTF-16BE", lf_newline: true); [c.convert("a\r"), c.convert("\nb"), c.convert("\r"), c.convert("c\r"), c.finish] }
t("finish twice") { c = C.new("UTF-8", "ISO-2022-JP"); [c.finish, c.finish] }
t("replace only") { c = C.new("UTF-8", "US-ASCII", replace: "x"); [c.convert("\u3042"), c.replacement] }
t("replace inv only") { c = C.new("UTF-8", "US-ASCII", invalid: :replace, replace: "x"); [c.convert("\xff"), c.convert("\u3042")] }
t("xml empty") { c = C.new("UTF-8", "EUC-JP", xml: :attr); [c.finish] }
t("xml crlf") { c = C.new("UTF-8", "EUC-JP", xml: :attr, crlf_newline: true); [c.convert("a\n"), c.finish, c] }
t("fallback") { c = C.new("UTF-8", "US-ASCII", fallback: { "\u3042" => "x" }); c.convert("\u3042") }
t("repl utf16") { c = C.new("UTF-8", "UTF-16", invalid: :replace); [c.replacement, c.replacement.encoding, c.convert("\xffa").b] }
t("repl= nil") { C.new("UTF-8", "ISO-2022-JP").replacement = nil }
t("repl= none") { c = C.new("", ""); c.replacement = "\u3042"; [c.replacement, c.replacement.encoding] }
# a replacement that is broken, but the destination's: its bytes
t("repl= broken") { c = C.new("UTF-16BE", "UTF-8", invalid: :replace); c.replacement = "\xFF"; [c.replacement, c.convert("\xDC\x00\x00a".b)] }
t("repl= broken undef") { c = C.new("UTF-8", "EUC-JP", undef: :replace); c.replacement = "\xFFx".dup.force_encoding("EUC-JP"); [c.replacement, c.convert("a\u{1F600}b\u{1F600}")] }
t("repl= broken quote") { c = C.new("UTF-8", "EUC-JP", undef: :replace, xml: :attr); c.replacement = "\xFF".dup.force_encoding("EUC-JP"); [c.convert("a\u{1F600}b"), c.finish] }
t("repl= broken other") { c = C.new("UTF-8", "EUC-JP", undef: :replace); c.replacement = "\xFF" }
t("conv obj") { o = Object.new; def o.to_str = "\u3042"; C.new("UTF-8", "EUC-JP").convert(o) }
class Latin < C
  def initialize(from) = super(from, "UTF-8")
  def hi = convert("\xE9".b)
end
t("subclass") { l = Latin.new("ISO-8859-1"); [l, l.hi, l.is_a?(C)] }
