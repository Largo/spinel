# A converter made from a list of steps: each character goes through every
# one of them, so what a step between does not have is an error of that step,
# and what it changes stays changed.
def t(l)
  r = begin
    yield
  rescue Exception => e
    [e.class, e.message]
  end
  puts "#{l}: #{r.inspect}"
end
C = Encoding::Converter
def steps(*names) = names.each_cons(2).to_a
def pc(c, src, flags = nil)
  s = +src
  d = +""
  out = []
  8.times do
    r = c.primitive_convert(s, d, nil, nil, flags)
    out << [r, s.b, d.b, c.primitive_errinfo, c.last_error&.message]
    break if r == :finished || r == :source_buffer_empty
  end
  out
end
t("ascii between") { C.new(steps("UTF-8", "US-ASCII", "UTF-16BE")).convert("\u00e9") }
t("ascii fits") { C.new(steps("UTF-8", "US-ASCII", "UTF-16BE")).convert("ab").b }
t("latin between") { pc(C.new(steps("UTF-8", "ISO-8859-1", "UTF-16BE")), "a\u00e9\u3042b") }
t("from utf-16") { pc(C.new(steps("UTF-16LE", "ISO-8859-1", "UTF-8")), "a\u00e9\u3042b".encode("UTF-16LE")) }
t("from euc") { pc(C.new(steps("EUC-JP", "ISO-8859-1", "UTF-8")), "a\u3042b".encode("EUC-JP")) }
t("last step") { pc(C.new(steps("UTF-8", "UTF-16LE", "EUC-JP")), "a\u00e9\u3042\u{1F600}b") }
t("invalid") { pc(C.new(steps("UTF-8", "UTF-16LE", "UTF-8")), "a\u00e9\xFFb") }
t("incomplete") { pc(C.new(steps("UTF-8", "UTF-16LE", "UTF-8")), "a\u00e9b\xE3\x81") }
t("no unicode between") { pc(C.new(steps("UTF-8", "EUC-JP", "Shift_JIS")), "a\u3042\u00e9\u00A5b") }
t("euc between") { pc(C.new(steps("UTF-8", "EUC-JP", "UTF-8")), "a\uFF5E\u30FC\u2212") }
t("windows between") { pc(C.new(steps("UTF-8", "Windows-31J", "EUC-JP")), "a\uFF5E\uFF0D") }
t("five") { pc(C.new(steps("ISO-8859-1", "UTF-8", "US-ASCII", "UTF-8", "UTF-16LE")), "a\xE9b".b) }
t("both fail") { pc(C.new(steps("UTF-8", "ISO-8859-1", "EUC-JP")), "a\u00a7\u00e9\u3042\u00ADb") }
t("partial") { pc(C.new(steps("UTF-8", "ISO-8859-1", "US-ASCII")), "a\u3042\u00e9b", C::PARTIAL_INPUT) }
t("after output") { pc(C.new(steps("UTF-8", "ISO-8859-1", "US-ASCII")), "a\u3042\u00e9b", C::AFTER_OUTPUT) }
t("same end") { pc(C.new(steps("EUC-JP", "UTF-8", "EUC-JP")), "a\xA4\xA2\xFFb".b) }
t("back to utf-8") { c = C.new(steps("UTF-8", "UTF-16BE", "UTF-8", "ISO-8859-1")); [c.convert("a\u00e9b"), (c.convert("\u3042") rescue [$!.class, $!.message])] }
t("jis between") { c = C.new(steps("UTF-8", "ISO-2022-JP", "UTF-8")); [c.convert("a\u3042b"), c.finish] }
t("jis between undef") { pc(C.new(steps("UTF-8", "ISO-2022-JP", "UTF-8")), "a\u00e9b") }
t("marked between") { c = C.new(steps("UTF-8", "UTF-16", "UTF-8")); [c.convert("a\u3042b"), c.finish] }
t("mac first") { c = C.new(steps("UTF-8-MAC", "UTF-8", "ISO-8859-1", "UTF-8")); [c.convert("e\u0301x"), c.finish] }
t("mac between") { c = C.new(steps("UTF-8", "UTF-8-MAC", "UTF-8")); [c.convert("e\u0301xe"), c.convert("\u0301"), c.convert("e"), c.finish] }
t("kana held") { c = C.new(steps("UTF-8", "CP50220", "UTF-8")); [c.convert("\uFF76"), c.convert("\uFF9Ea\uFF76"), c.finish] }
t("kana held undef") { pc(C.new(steps("UTF-8", "CP50220", "UTF-8", "ISO-8859-1")), "a\uFF76\u3042b\uFF76").map { |r, _, d, *e| [r, d, *e] } }
t("insert") { c = C.new(steps("UTF-8", "ISO-8859-1", "UTF-16BE")); s = +"a\u3042b"; d = +""; [c.primitive_convert(s, d), c.insert_output("?"), c.primitive_convert(s, d), d.b, c.putback] }
t("small output") { c = C.new(steps("UTF-8", "ISO-8859-1", "UTF-16BE")); s = +"ab\u3042c"; r = []; 6.times { d = +""; r << [c.primitive_convert(s, d, nil, 2), d.b, s.dup] }; r }
t("crlf") { c = C.new([["UTF-8", "US-ASCII"], "crlf_newline", ["US-ASCII", "UTF-16BE"]]); [c.convpath, c.convert("a\nb").b, c.finish] }
t("universal") { c = C.new([["UTF-8", "ISO-8859-1"], ["ISO-8859-1", "UTF-8"], "universal_newline"]); [c.convert("a\r\nb\rc\r"), c.finish] }
t("readers") { c = C.new(steps("UTF-8", "US-ASCII", "UTF-16BE")); [c, c.convpath, c.source_encoding, c.destination_encoding, c.replacement] }
t("equal") { a = C.new(steps("UTF-8", "US-ASCII", "UTF-16BE")); [a == C.new(steps("UTF-8", "US-ASCII", "UTF-16BE")), a == C.new("UTF-8", "UTF-16BE"), a == C.new(steps("UTF-8", "ISO-8859-1", "UTF-16BE")), C.new(steps("ISO-8859-1", "UTF-8", "EUC-JP")) == C.new("ISO-8859-1", "EUC-JP")] }
# steps that do not follow one another pass the bytes on as they are
t("other bytes") { c = C.new([["UTF-8", "ISO-8859-1"], ["EUC-JP", "UTF-8"]]); [c.convpath, c.source_encoding, c.destination_encoding, c.convert("a"), c.convert("\u00a4\u00a2")] }
t("other bytes bad") { pc(C.new([["UTF-8", "ISO-8859-1"], ["EUC-JP", "UTF-8"]]), "a\u00ffb") }
t("other bytes cut") { pc(C.new([["UTF-8", "ISO-8859-1"], ["EUC-JP", "UTF-8"]]), "a\u00a4b") }
t("other bytes end") { pc(C.new([["UTF-8", "ISO-8859-1"], ["EUC-JP", "UTF-8"]]), "a\u00a4") }
t("other bytes undef") { pc(C.new([["UTF-8", "ISO-8859-1"], ["EUC-JP", "UTF-8"], ["UTF-8", "US-ASCII"]]), "a\u00a4\u00a2b") }
