# A Regexp made from a String has the String's encoding where that has
# characters past ASCII: Regexp.new, a literal with parts put in, Regexp.union
# and a String given to match. It was a UTF-8 Regexp of the bytes for all but
# binary Strings, so the second byte of a Shift_JIS character was a character
# of the pattern. A subject with characters of another encoding than the
# Regexp's raises Encoding::CompatibilityError.
def t(l)
  r = yield
  puts "#{l}: #{r.inspect}"
rescue ArgumentError, RegexpError, Encoding::CompatibilityError => e
  puts "#{l}: #{e.class}: #{e.message}"
end

sj = "\x83\x62b".dup.force_encoding("Shift_JIS")
subjects = {
  "sj" => sj, "wj" => "\x83\x62b".dup.force_encoding("Windows-31J"), "bin" => "a\xE9b".b,
  "utf8" => "a\u00e9b", "latin" => "a\xE9b".dup.force_encoding("ISO-8859-1"),
  "sj ascii" => "b".dup.force_encoding("Shift_JIS"), "bin ascii" => "ab".b, "ascii" => "ab",
  "utf16" => "ab".encode("UTF-16LE"), "empty utf16" => "".encode("UTF-16LE"), "empty" => "".b
}
texts = {
  "sj" => "\x83\x62".dup.force_encoding("Shift_JIS"), "latin" => "\xE9".dup.force_encoding("ISO-8859-1"),
  "sj ascii" => "b".dup.force_encoding("Shift_JIS"), "bin" => "\xE9".b, "bin ascii" => "b".b, "utf8" => "\u00e9"
}
res = { "/é/" => /é/, "/b/u" => /b/u, "/b/" => /b/, "/b/s" => /b/s, "/b/e" => /b/e }
texts.each do |k, v|
  t("new #{k}") { r = Regexp.new(v); res["new #{k}"] = r; [r.encoding, r.fixed_encoding?, r, r.to_s.bytes] }
  t("interpolated #{k}") { r = /#{v}/; [r.encoding, r.fixed_encoding?, r] }
  t("union #{k}") { r = Regexp.union(v); [r.encoding, r.fixed_encoding?, r] }
  t("union array #{k}") { r = Regexp.union([v, "z"]); [r.encoding, r.fixed_encoding?, r] }
  t("match #{k}") { m = sj.match(v); m && [m[0], m.begin(0)] }
  t("match? #{k}") { sj.match?(v) }
end
res.each do |k, r|
  subjects.each do |l, s|
    t("#{k} =~ #{l}") { [s =~ r, s.match?(r), s.sub(r, "Z"), s.gsub(r) { "Z" }, s.scan(r).size, s.index(r), s.split(r).size, r.match(s)&.begin(0), r === s] }
  end
end
t("case") { case "é" when Regexp.new(sj) then 1 else 2 end }
t("class") { sj =~ Regexp.new("[\x82\x9F-\x83\x96]".dup.force_encoding("Shift_JIS")) }
t("once") { [1, 2].map { |i| sj =~ /#{texts["sj"]}/o } }

# the text of such a Regexp, and one made of it
sl = Regexp.new("\x83\x62/b\\/".dup.force_encoding("Shift_JIS"))
s2 = "z\x83\x62/b/".dup.force_encoding("Shift_JIS")
t("to_s") { [sl.to_s, sl.inspect, sl.source] }
t("to_s bin") { r = Regexp.new("\xC3a".b); [r.to_s, r.inspect] }
t("again") { r = Regexp.new(sl); [r.source, r.encoding, r == sl, s2 =~ r] }
t("union of it") { r = Regexp.union(sl, "z"); [r.source, r.encoding, s2.gsub(r) { "-" }] }
t("interpolated again") { s2.gsub(/#{sl}|z/) { "-" } }
t("==") { a = Regexp.new("\x83\x62".b); b = Regexp.new(texts["sj"]); [a == b, b == Regexp.new(texts["sj"].dup), [a, b, a].uniq.size] }

# an escaped text keeps the characters whose second byte is a metacharacter
po = "\x83\x7C.\x83\x5C".dup.force_encoding("Shift_JIS")
t("escape") { Regexp.escape(po) }
t("escaped") { ("a" + po) =~ Regexp.new(Regexp.escape(po)) }
t("union of the text") { Regexp.union(po, "x").source }

# broken text makes no Regexp
bad = "\x83".dup.force_encoding("Shift_JIS")
t("broken new") { Regexp.new(bad) }
t("broken match") { sj.match(bad) }
t("broken interpolated") { "a" =~ /#{bad}/ }
t("broken utf8") { Regexp.new("\xC3") }

# a character property gives a Regexp its source's encoding, too
t("property") { [/\p{Alpha}/.encoding, /\P{Alpha}/.fixed_encoding?, /[\p{Alpha}1]/.fixed_encoding?, /[[:alpha:]]/.fixed_encoding?, /\\p{Alpha}/.fixed_encoding?] }
t("property of a String") { [Regexp.new("\\p{Alpha}").encoding, Regexp.new("\\p{Alpha}".b).encoding, Regexp.new("\\\\p{Alpha}".b).fixed_encoding?] }
t("property utf8") { ["aé"[/\p{Alpha}+/], "ab".b[/\p{Alpha}+/]] }
t("property bin") { "a\xE9".b =~ /\p{Alpha}/ }
t("property sj") { sj =~ /\p{Alpha}/ }
t("property bin of bin") { "a\xE9".b =~ Regexp.new("\\p{Alpha}".b) }

# so does a byte past ASCII written as an escape
t("escape bin") { [Regexp.new("\\xE9".b), Regexp.new("\\351".b), Regexp.new("\\xA4\\xA2".encode("EUC-JP"))].map(&:encoding) }
t("no escape") { ["\\x9", "\\20", "\\x41", "\\\\xE9"].map { |s| Regexp.new(s.b).encoding } }
t("escape again") { [Regexp.new(/\xE9/n.source) == /\xE9/n, "a\xE9".b.gsub(Regexp.new("\\xE9".b), "x"), /#{"\\xE9".b}z/.encoding] }
t("escape utf8") { "é" =~ Regexp.new("\\xE9".b) }

# the text of a boxed Regexp in a literal and in a String
[Regexp.new(texts["sj"]), Regexp.new(texts["latin"]), Regexp.new("\xE9".b), /é/, /a/, :é, 1].each_with_index do |r, i|
  t("boxed #{i}") { l = /b?#{r}/; [l.encoding, l, "#{r}".encoding, "z#{r}".valid_encoding?] }
end
