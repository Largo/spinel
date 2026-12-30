# The operands of Regexp.union that have an encoding of their own -- a Regexp
# with a fixed one, a String with characters past ASCII -- have to have the
# same: two that differ raise ArgumentError, where the union was made from the
# bytes of both. One in UTF-16 goes with no ASCII. The union has the encoding
# where its text needs one.
def t(l)
  r = yield
  puts "#{l}: #{r.inspect} #{r.encoding} #{r.fixed_encoding?} #{r.options}"
rescue ArgumentError, TypeError => e
  puts "#{l}: #{e.class}: #{e.message}"
end

sj = "\x83\x62b".dup.force_encoding("Shift_JIS")
wj = "\x83\x62".dup.force_encoding("Windows-31J")
euc = "\xA4\xA2".dup.force_encoding("EUC-JP")
latin = "\xE9".dup.force_encoding("ISO-8859-1")
utf16 = "ab".encode("UTF-16LE")

# the operands known by their kinds
t("u a") { Regexp.union(/b/u, /a/) }
t("a u") { Regexp.union(/a/, /b/u) }
t("u é") { Regexp.union(/b/u, "é") }
t("u bin") { Regexp.union(/b/u, "\xE9".b) }
t("é bin") { Regexp.union("é", "\xE9".b) }
t("bin é") { Regexp.union("\xE9".b, "é") }
t("é bin re") { Regexp.union(/é/, Regexp.new("\xE9".b)) }
t("bin re é") { Regexp.union(Regexp.new("\xE9".b), "é") }
t("n é") { Regexp.union(/b/n, "é") }
t("n a") { Regexp.union(/b/n, /a/) }
t("n escape a") { Regexp.union(/\xE9/n, "a") }
t("n escape é") { Regexp.union(/\xE9/n, "é") }
t("s a") { Regexp.union(/b/s, /a/) }
t("s s") { Regexp.union(/b/s, /b/s) }
t("s u") { Regexp.union(/b/s, /b/u) }
t("s é") { Regexp.union(/b/s, "é") }
t("s e") { Regexp.union(/b/s, /b/e) }
t("s sj") { Regexp.union(/b/s, sj) }
t("s wj") { Regexp.union(/b/s, wj) }
t("s escape a") { Regexp.union(/\x83\x62/s, "a") }
t("s escape wj") { Regexp.union(/\x83\x62/s, wj) }
t("e escape a") { Regexp.union(/\xA4\xA2/e, /a/) }
t("e euc") { Regexp.union(euc, /b/e) }
t("property a") { Regexp.union(/\p{L}/, "a") }
t("property bin") { Regexp.union(/\p{L}/, "\xE9".b) }
t("ascii utf16") { Regexp.union("x", utf16) }
t("utf16 ascii") { Regexp.union(utf16, /x/) }
t("utf16 é") { Regexp.union(utf16, "é") }
t("é utf16") { Regexp.union("é", utf16) }
t("ascii é utf16") { Regexp.union("x", "é", utf16) }
t("ascii of others") { Regexp.union("x".b, "y".dup.force_encoding("Shift_JIS"), "z") }
t("fixed bin ascii") { Regexp.union(Regexp.new("b".b, Regexp::FIXEDENCODING), "x") }
t("one") { Regexp.union(/b/s) }

# in an Array, boxed or not, and splatted
t("strings") { Regexp.union([sj, latin]) }
t("strings same") { Regexp.union([sj, sj]) }
t("strings ascii") { Regexp.union(["x", latin]) }
t("mixed") { Regexp.union([/b/s, "é"]) }
t("mixed back") { Regexp.union(["é", /b/s]) }
t("mixed ascii") { Regexp.union([/b/u, "z"]) }
t("splat") { Regexp.union(*[sj, "é"]) }
t("type first") { Regexp.union(["é", 1, "\xE9".b]) }
all = ["é", "\xE9".b, utf16, /b/e, "x", :a, [sj, "é"], [latin]]
t("boxed é bin") { Regexp.union(all[0], all[1]) }
t("boxed é e") { Regexp.union(all[0], all[3]) }
t("boxed ascii e") { Regexp.union(all[4], all[3]) }
t("boxed ascii utf16") { Regexp.union(all[4], all[2]) }
t("boxed ascii bin") { Regexp.union(all[4], all[1]) }
t("boxed symbol") { Regexp.union(all[0], all[5]) }
t("boxed array") { Regexp.union(all[6]) }
t("boxed array of one") { Regexp.union(all[7]) }

# what such a union finds
p ("a\xE9b".dup.force_encoding("ISO-8859-1")).gsub(Regexp.union(latin, "b")) { "-" }
p ("a" + sj).index(Regexp.union("b", sj)), sj.sub(Regexp.union("b", "z"), "-")
p "a\x83\x62".b =~ Regexp.union(/\x83\x62/n, "b")
