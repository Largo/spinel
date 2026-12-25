# spinel: share
# A String in an encoding past UTF-8 and ASCII-8BIT keeps its name through
# String's methods, and joins what CRuby's compatibility rule lets it join.
def show(label)
  v = yield
  puts "#{label}: #{v.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end
l1 = "h\u00e9".encode("ISO-8859-1")
w1 = "\u20ac".encode("Windows-1252")
a1 = "abc".encode("ISO-8859-1")
bin = "\xFF\xFE".b
u8 = "\u00fc"
show("l1+w1") { l1 + w1 }
show("l1+bin") { l1 + bin }
show("bin+l1") { bin + l1 }
show("l1+u8") { l1 + u8 }
show("u8+l1") { u8 + l1 }
show("a1+w1") { [a1 + w1, (a1 + w1).encoding] }
show("w1+a1") { [w1 + a1, (w1 + a1).encoding] }
show("a1+u8") { [a1 + u8, (a1 + u8).encoding] }
show("u8+a1") { [u8 + a1, (u8 + a1).encoding] }
show("abc+l1") { ["abc" + l1, ("abc" + l1).encoding] }
show("l1+lit") { [l1 + "x", (l1 + "x").encoding] }
show("l1+litu") { l1 + "\u00e9" }
show("interp mix") { "#{l1}#{w1}" }
show("interp ascii") { ["#{a1}#{w1}", "#{a1}#{w1}".encoding] }
show("<<1") { s = +"abc"; s << l1; [s, s.encoding] }
show("<<2") { s = +"abc"; s << l1 << "def"; [s, s.encoding] }
show("<<3") { s = l1.dup; s << w1; s }
show("<<4") { s = l1.dup; s << u8; s }
show("<<5") { s = u8.dup; s << l1; s }
show("<<6") { s = a1.dup; s << u8; [s, s.encoding] }
show("<<7") { s = a1.dup; s << w1; [s, s.encoding] }
show("<<8") { s = l1.dup; s << bin; s }
show("<<9") { s = String.new; s << l1; [s, s.encoding] }
show("concat2") { s = +"a"; s.concat(l1, "b"); [s, s.encoding] }
show("interp <<") { s = +"a"; s << "#{l1};"; [s, s.encoding] }
show("replace") { s = +"\u00e9"; s.replace(l1); [s, s.encoding] }
show("replace back") { s = l1.dup; s.replace("\u00e9"); [s, s.encoding] }
show("clear") { s = l1.dup; s.clear; s.encoding }
show("insert") { s = l1.dup; s.insert(1, "x"); [s, s.encoding] }
show("[]=") { s = l1.dup; s[0] = "J"; [s, s.encoding] }
show("[]= u8") { s = l1.dup; s[0] = "\u00e9"; s }
show("prepend") { s = l1.dup; s.prepend("ab"); [s, s.encoding] }
show("join mix") { [l1, w1].join }
show("join") { r = [l1, "x", l1].join(","); [r, r.encoding] }
show("join poly") { r = [l1, 1, :a].join(","); [r, r.encoding] }
show("dedup") { x = -l1; y = -("h\xE9".b); [x.encoding, y.encoding] }
show("hash key") { h = { l1 => 1 }; h.keys[0].encoding }
show("hash get") { h = { l1 => 1 }; h[l1.dup] }
show("utf16 +") { "a".encode("UTF-16LE") + "b" }
show("utf16 ascii_only") { "a".encode("UTF-16LE").ascii_only? }
show("utf16 force ascii_only") { "ab".dup.force_encoding("UTF-16LE").ascii_only? }
show("utf16+utf16") { x = "a\u00e9".encode("UTF-16LE"); [(x + x).bytes, (x + x).encoding] }
show("compat1") { Encoding.compatible?(l1, w1) }
show("compat2") { Encoding.compatible?(a1, w1) }
show("compat3") { Encoding.compatible?("a".encode("UTF-16LE"), "b") }
show("casecmp") { l1.casecmp("H\u00e9".encode("ISO-8859-1")) }
show("tr") { r = l1.tr("h", "j"); [r, r.encoding] }
show("delete") { r = l1.delete("h"); [r, r.encoding] }
show("squeeze") { r = (l1 + l1).squeeze("h"); [r, r.encoding] }
show("center") { r = l1.center(6, "*"); [r, r.encoding] }
show("partition") { l1.partition("h").map(&:encoding) }
show("lines") { (l1 + "\n" + l1).lines.map(&:encoding) }
show("each_line") { r = []; (l1 + "\n").each_line { |x| r << x.encoding }; r }
show("succ") { r = "az".encode("ISO-8859-1").succ; [r, r.encoding] }
show("chomp") { r = (l1 + "\n").chomp; [r, r.encoding] }
show("lstrip") { r = ("  " + l1).lstrip; [r, r.encoding] }
show("capitalize") { r = l1.capitalize; [r, r.encoding] }
show("swapcase") { r = l1.swapcase; [r, r.encoding] }
show("start_with") { l1.start_with?("h") }
show("include") { l1.include?("\u00e9") }
show("format") { r = format("%s!", l1); [r, r.encoding] }
show("format pct") { r = "%s!" % l1; [r, r.encoding] }
show("%-5s") { r = format("%-5s|", l1); [r, r.encoding] }
show("match") { l1 =~ /h/ }
show("scan") { (l1 + l1).scan(/h/).map(&:encoding) }
show("split re") { (l1 + "," + l1).split(/,/).map(&:encoding) }
show("gsub block") { r = l1.gsub("h") { "j" }; [r, r.encoding] }
show("gsub hash") { r = l1.gsub(/h/, "h" => "j"); [r, r.encoding] }
show("pre_match") { l1 =~ /h/; [$~[0].encoding, $'.encoding, $`.encoding] }
show("marshal") { Marshal.dump([l1, l1.dup, a1]) }
show("marshal back") { Marshal.load(Marshal.dump([l1, l1.dup, w1, u8, bin])).map(&:encoding) }
show("each_char") { r = []; l1.each_char { |c| r << c.encoding }; r }
show("chars") { l1.chars.map(&:encoding) }
show("codepoints") { l1.codepoints }
show("sum") { l1.sum }
show("unpack1") { l1.unpack1("C*") }
show("b") { [l1.b, l1.b.encoding, l1.encoding] }
show("string.new") { String.new(l1).encoding }
show("clone") { l1.clone.encoding }
show("+@") { (+l1).encoding }
show("itself frozen") { l1.dup.freeze.encoding }
show("slice!") { s = l1.dup; r = s.slice!(0, 1); [r.encoding, s.encoding] }
show("chop") { l1.chop.encoding }
show("reverse") { l1.reverse.encoding }
show("%") { l1 % [] rescue "e" }
show("*") { (l1 * 3).bytes }
show("hex") { "ff".encode("ISO-8859-1").hex }
show("to_i") { "12".encode("ISO-8859-1").to_i }
show("sort") { [l1, w1, a1].sort.map(&:encoding) }
show("puts") { $stdout.puts "abc".encode("ISO-8859-1"); 1 }
show("unknown enc") { "a".force_encoding("foo") }
show("scrub block") { "a\x82 b".b.force_encoding("Shift_JIS").scrub { |b| "<#{b.unpack1("H*")}>" } }
