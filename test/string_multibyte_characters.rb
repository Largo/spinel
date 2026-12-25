# spinel: share
# length, [], []=, index, reverse, split and the like read the characters of
# Shift_JIS, EUC, GBK, GB18030, Big5, UTF-16 and UTF-32, not their bytes.
# Strings in multibyte and wide encodings, read by their characters
def show(label)
  v = yield
  puts "#{label}: #{v.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end
def hexs(a) = a.map { |x| x.unpack1("H*") }
TEXT = "a\u65e5b\u672c\u8a9ec"
%w[Shift_JIS EUC-JP Windows-31J GBK GB18030 Big5 UTF-16LE UTF-16BE UTF-32LE UTF-32BE EUC-KR].each do |en|
  t = en == "EUC-KR" ? "a\uac00b\ub098\ub2e4c" : en.start_with?("G", "Big") ? "a\u4e2db\u6587\u5b57c" : TEXT
  s = t.encode(en)
  one = s[1]
  show("#{en} length") { [s.length, s.size, s.bytesize] }
  show("#{en} [i]") { hexs([s[0], s[1], s[-1], s[2], s[-2]]) }
  show("#{en} [i] nil") { [s[6], s[-7]] }
  show("#{en} [a,b]") { hexs([s[1, 2], s[3, 9], s[6, 1], s[0, 0]]) }
  show("#{en} [r]") { hexs([s[1..], s[1..2], s[1...-1], s[-3..]]) }
  show("#{en} enc") { [s[1].encoding, s[1, 2].encoding, s[6, 1].encoding] }
  show("#{en} chars") { hexs(s.chars) }
  show("#{en} each_char") { r = []; s.each_char { |c| r << c }; hexs(r) }
  show("#{en} reverse") { s.reverse.unpack1("H*") }
  show("#{en} index") { [s.index(one), s.index(s[3]), s.index(s[4], 2)] }
  show("#{en} chop") { s.chop.unpack1("H*") }
  show("#{en} chop2") { s.chop.chop.unpack1("H*") }
  show("#{en} []=") { x = s.dup; x[1] = s[0]; x.unpack1("H*") }
  show("#{en} []= 2") { x = s.dup; x[1, 2] = one; x.unpack1("H*") }
  show("#{en} insert") { x = s.dup; x.insert(2, one); x.unpack1("H*") }
  show("#{en} slice!") { x = s.dup; y = x.slice!(1, 2); [x, y].map { |q| q.unpack1("H*") } }
  show("#{en} ljust") { s.ljust(8, s[0]).unpack1("H*") }
  show("#{en} count") { s.count(one) }
  show("#{en} delete") { s.delete(one).unpack1("H*") }
  show("#{en} squeeze") { (one + one + s).squeeze.unpack1("H*") }
  show("#{en} ord") { [s.ord, one.ord] }
  show("#{en} codepoints") { s.codepoints }
  show("#{en} start_with") { [s.start_with?(s[0]), s.end_with?(s[-1]), s.include?(one)] }
  show("#{en} slice(str)") { s[one] == one }
  show("#{en} partition") { hexs(s.partition(one)) }
  show("#{en} split") { hexs(s.split(one)) }
end
# a trail byte that reads as ASCII is none
sj = "\u8868\u30bd-\u80fd".encode("Shift_JIS")   # 95 5c 83 5c 2d 94 5c
show("sjis backslash") { [sj.include?("\\"), sj.index("\\"), sj.count("\\"), sj.start_with?("\\")] }
show("sjis delete") { sj.delete("\\").unpack1("H*") }
show("sjis tr") { sj.tr("\\", "/").unpack1("H*") }
show("sjis upcase") { "\u30a2a".encode("Shift_JIS").upcase.unpack1("H*") }
show("invalid") { x = "a\x82".b.force_encoding("Shift_JIS"); [x.length, x.chars.map(&:bytesize)] }
show("surrogates") { x = "a\u{1f600}b".encode("UTF-16LE"); [x.length, x[1].bytesize, x.codepoints, x.reverse.unpack1("H*")] }
