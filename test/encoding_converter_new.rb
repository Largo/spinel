# The class that converts between two encodings step by step: its constants,
# what it is made from (names, options, flags, a path of steps), the path it
# goes, and what it refuses.
def t(l)
  r = begin
    yield
  rescue Exception => e
    [e.class, e.message]
  end
  puts "#{l}: #{r.inspect}"
end
C = Encoding::Converter
t("consts") { C.constants.sort.map { |c| [c, C.const_get(c)] } }
t("methods") { C.instance_methods(false).sort }
t("new") { C.new("UTF-8", "EUC-JP") }
t("new enc") { C.new(Encoding::UTF_8, Encoding::EUC_JP) }
t("new bad") { C.new("UTF-8", "xyz") }
t("new bad2") { C.new("abc", "xyz") }
t("new same") { C.new("UTF-8", "UTF-8") }
t("new bin") { C.new("ASCII-8BIT", "UTF-8") }
t("new empty") { c = C.new("", "", universal_newline: true); [c, c.source_encoding, c.destination_encoding, c.convpath, c.convert("a\r\nb\rc\r"), c.finish] }
t("new empty2") { C.new("", "") }
t("new nl") { c = C.new("UTF-16BE", "UTF-8", universal_newline: true); [c, c.convpath] }
t("new nl2") { c = C.new("EUC-JP", "UTF-16LE", crlf_newline: true); [c, c.convpath] }
t("new nl flag") { c = C.new("UTF-16BE", "UTF-8", C::UNIVERSAL_NEWLINE_DECORATOR); [c, c.convpath] }
t("new nil") { C.new(nil, "UTF-8") }
t("new nil opt") { C.new("UTF-8", "EUC-JP", nil) }
t("new path") { c = C.new([["UTF-8", "EUC-JP"]]); [c, c.convpath, c.source_encoding, c.destination_encoding] }
t("new path3") { C.new([]) }
t("new path4") { C.new([["UTF-8", "xx"]]) }
t("new path5") { C.new(["foo"]) }
t("new path6") { C.new([["UTF-8"]]) }
t("new path7") { C.new([["ISO-8859-1", "EUC-JP"]]) }
t("new path8") { c = C.new([["ISO-8859-1", "UTF-8"], ["UTF-8", "EUC-JP"]]); [c, c.convpath] }
t("new args") { C.new }
t("new args2") { C.new("UTF-8") }
t("convpath") { C.new("ISO-8859-1", "EUC-JP").convpath }
t("convpath2") { C.new("ISO-8859-1", "ISO-2022-JP", universal_newline: true).convpath }
t("convpath3") { C.new("ISO-8859-1", "UTF-8", xml: :attr).convpath }
t("convpath4") { C.new("ISO-8859-1", "UTF-8", xml: :text).convpath }
t("convpath5") { C.new("ISO-8859-1", "UTF-16", xml: :text, newline: :crlf).convpath }
t("convpath6") { C.new("UTF-16", "UTF-8", xml: :attr, newline: :universal).convpath }
t("convpath7") { C.new("UTF-8", "ISO-8859-1", newline: :lf).convpath }
t("search") { C.search_convpath("ISO-8859-1", "EUC-JP") }
t("search nl") { C.search_convpath("ISO-8859-1", "EUC-JP", universal_newline: true) }
t("search nl2") { C.search_convpath("ISO-8859-1", "UTF-32BE", crlf_newline: true) }
t("search bad") { C.search_convpath("ISO-8859-1", "foo") }
t("search same") { C.search_convpath("UTF-8", "UTF-8") }
t("ascii") { ["ISO-2022-JP", "UTF-16BE", "UTF-16", "UTF-32LE", "UTF-8", "xml_attr_escape", "EUC-JP", "foo", "UTF-7", "CP50221", "CP50220"].map { |e| C.asciicompat_encoding(e) } }
t("ascii enc") { C.asciicompat_encoding(Encoding::UTF_16BE) }
t("==") { [C.new("UTF-8", "EUC-JP") == C.new("UTF-8", "EUC-JP"), C.new("UTF-8", "EUC-JP") == C.new("UTF-8", "ISO-8859-1"), C.new("UTF-8", "EUC-JP") == 1] }
t("==2") { a = C.new("UTF-8", "EUC-JP"); b = C.new("UTF-8", "EUC-JP"); a.convert("\xE3"); a == b }
t("flags") { c = C.new("UTF-8", "US-ASCII", C::UNDEF_REPLACE | C::INVALID_REPLACE | C::CRLF_NEWLINE_DECORATOR); c.convert("a\u3042\xff\n") }
t("flags and kw") { C.new("UTF-8", "EUC-JP").primitive_convert(+"a", +"", nil, nil, 0, partial_input: true) }
t("none finish") { c = C.new("", ""); [c.convert("a"), c.finish, c.convert("b"), c.primitive_errinfo, c.replacement, c.replacement.encoding, c.convpath, c.convert("\xff").encoding, c.convert("a".encode("UTF-16LE")).encoding] }
t("none enc") { c = C.new("", "", crlf_newline: true); [c.convert("a\n".encode("UTF-16LE")), c.convert("a\xFF\n".b).encoding, c.convert("x").encoding, c.replacement] }
t("half none") { C.new("", "UTF-8") }
t("half none2") { C.new("UTF-8", "") }
t("half none3") { C.new("UTF-8", "", universal_newline: true) }
t("alias") { c = C.new("latin1", "utf-8"); [c, c.source_encoding, c.convpath] }
t("alias2") { c = C.new("sjis", "eucjp"); [c, c.source_encoding, c.convpath] }
t("alias3") { c = C.new("CP932", "locale"); [c, c.source_encoding, c.convpath] }
t("case") { c = C.new("Iso-8859-1", "UTF-8"); [c, c.source_encoding, c.convpath] }
t("utf8mac") { c = C.new("UTF-8-MAC", "UTF-8"); [c, c.convpath, c.convert("e"), c.convert("\u0301"), c.convert("x"), c.finish] }
t("two nl") { C.new("UTF-8", "EUC-JP", universal_newline: true, crlf_newline: true) }
t("two nl2") { C.new("UTF-8", "EUC-JP", C::UNIVERSAL_NEWLINE_DECORATOR | C::CRLF_NEWLINE_DECORATOR) }
t("newline bad") { C.new("UTF-8", "EUC-JP", newline: :foo) }
t("newline bad2") { C.new("UTF-8", "EUC-JP", newline: 1) }
t("xml bad") { C.new("UTF-8", "EUC-JP", xml: :foo) }
t("inv bad") { C.new("UTF-8", "EUC-JP", invalid: :foo) }
t("undef bad") { C.new("UTF-8", "EUC-JP", undef: 1) }
t("replace bad") { C.new("UTF-8", "EUC-JP", replace: 1) }
t("replace broken") { C.new("UTF-8", "EUC-JP", replace: "\xff") }
t("replace undefd") { C.new("UTF-8", "US-ASCII", undef: :replace, replace: "\u3042") }
t("flags kw") { C.new("UTF-8", "EUC-JP", 0, universal_newline: true) }
t("hash pos") { C.new("UTF-8", "EUC-JP", { universal_newline: true }) }
t("flag str") { C.new("UTF-8", "EUC-JP", "x") }
t("flags xmlboth") { C.new("UTF-8", "EUC-JP", C::XML_TEXT_DECORATOR | C::XML_ATTR_CONTENT_DECORATOR) }
t("flags content") { c = C.new("UTF-8", "EUC-JP", C::XML_ATTR_CONTENT_DECORATOR); [c, c.convert("a\"<b"), c.finish, c.convpath] }
t("flags quote") { c = C.new("UTF-8", "EUC-JP", C::XML_ATTR_QUOTE_DECORATOR); [c, c.convert("a\"<b"), c.finish, c.convpath] }
t("flags text quote") { c = C.new("UTF-8", "EUC-JP", C::XML_TEXT_DECORATOR | C::XML_ATTR_QUOTE_DECORATOR); [c, c.convert("a\"<b"), c.finish, c.convpath] }
t("dup") { c = C.new("UTF-8", "EUC-JP"); c.dup.convert("a") }
t("clone") { c = C.new("UTF-8", "EUC-JP"); c.clone.convert("a") }
t("alloc") { C.allocate.convert("a") }
t("alloc2") { C.allocate.inspect }
# (a copy and an allocated one are open to no reader either)
[C.new("UTF-8", "EUC-JP").dup, C.new("UTF-8", "EUC-JP", undef: :replace, replace: "x").clone, C.allocate].each_with_index do |c, i|
  t("unopened #{i} source") { c.source_encoding }
  t("unopened #{i} destination") { c.destination_encoding }
  t("unopened #{i} convpath") { c.convpath }
  t("unopened #{i} replacement") { c.replacement }
  t("unopened #{i} replacement=") { c.replacement = "?" }
  t("unopened #{i} last_error") { c.last_error }
  t("unopened #{i} errinfo") { c.primitive_errinfo }
  t("unopened #{i} insert") { c.insert_output("a") }
  t("unopened #{i} putback") { c.putback }
  t("unopened #{i} inspect") { c.inspect }
end
t("eql") { a = C.new("UTF-8", "EUC-JP"); [a.eql?(C.new("UTF-8", "EUC-JP")), a == C.new("UTF-8", "EUC-JP", undef: :replace)] }
t("asciicompat nil") { C.asciicompat_encoding(nil) }
t("asciicompat arg") { C.asciicompat_encoding }
t("search args") { C.search_convpath("a") }
t("search xml") { C.search_convpath("UTF-8", "EUC-JP", xml: :attr, newline: :crlf) }
t("search none") { C.search_convpath("", "", universal_newline: true) }
t("search none2") { C.search_convpath("", "") }
t("search flags") { C.search_convpath("UTF-8", "EUC-JP", C::CRLF_NEWLINE_DECORATOR) }
t("search msg") { C.search_convpath("UTF-8", "x", universal_newline: true) }
t("new obj") { o = Object.new; def o.to_str = "UTF-8"; [C.new(o, "EUC-JP"), C.new("EUC-JP", o)] }
