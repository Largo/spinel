# A Regexp reads a Shift_JIS or EUC-JP subject by its characters: `.` is one,
# and no match begins inside one, where the second byte of a character is the
# byte of an ASCII letter. The engine read the bytes. Positions are the
# subject's own, by character or by byte as the method counts.
def t(l)
  r = yield
  puts "#{l}: #{r.inspect}"
rescue IndexError, ArgumentError, Encoding::CompatibilityError => e
  puts "#{l}: #{e.class}: #{e.message}"
end

class Holder
  attr_accessor :s
  def initialize(s) = @s = s
  def cut = @s.sub(/b/) { "Z" }
  def cut!(re) = @s.gsub!(re) { "Z" }
end

subjects = {
  "sj" => "\x83\x62b".dup.force_encoding("Shift_JIS"),
  "kana" => "\u3042\u3044 a".encode("Shift_JIS"),
  "euc" => "b\u3042 z\u3044".encode("EUC-JP"),
  "ascii" => "abc".dup.force_encoding("Shift_JIS"),
  "utf8" => "b\u3042 z\u3044",
  "bin" => "a\xE9b".b
}
subjects.each do |l, s|
  t("#{l} sub block") { s.sub(/b/) { "Z" } }
  t("#{l} sub") { s.sub(/b/, "Z") }
  t("#{l} sub hash") { s.sub(/b/, "b" => "H") }
  t("#{l} gsub block") { s.gsub(/b/) { |m| m + "Z" } }
  t("#{l} gsub") { s.gsub(/b/, "[\\0]") }
  t("#{l} gsub hash") { s.gsub(/b/, "b" => "H") }
  t("#{l} sub! block") { x = s.dup; [x.sub!(/b/) { "Z" }, x] }
  t("#{l} gsub!") { x = s.dup; [x.gsub!(/b/, "Z"), x] }
  t("#{l} gsub! block") { x = s.dup; [x.gsub!(/b/) { "Z" }, x] }
  t("#{l} gsub any block") { s.gsub(/./) { |m| "<#{m.bytesize}>" } }
  t("#{l} gsub any") { s.gsub(/./, "x") }
  t("#{l} gsub empty block") { s.gsub(//) { "-" } }
  t("#{l} gsub empty") { s.gsub(//, "-") }
  t("#{l} gsub enumerator") { s.gsub(/b/).to_a }
  t("#{l} gsub with_index") { s.gsub(/./).with_index { |m, i| "#{i}" } }
  t("#{l} scan any") { s.scan(/./) }
  t("#{l} scan groups") { s.scan(/(.)(.)/) }
  t("#{l} scan block") { r = []; s.scan(/./) { |m| r << m.bytes }; r }
  t("#{l} index") { [s.index(/b/), s.index(/.\z/), s.index(/b/, 1)] }
  t("#{l} rindex") { [s.rindex(/b/), s.rindex(/./), s.rindex(/./, -2)] }
  t("#{l} byteindex") { [s.byteindex(/b/), s.byteindex("b"), s.byteindex("b", 2)] }
  t("#{l} byterindex") { [s.byterindex(/./), s.byterindex("b"), s.byterindex("b", 0)] }
  t("#{l} byteindex at 1") { s.byteindex("b", 1) }
  t("#{l} byterindex at 1") { s.byterindex("b", 1) }
  t("#{l} split") { s.split(/b/) }
  t("#{l} split empty") { [s.split(//), s.split(//, 2), s.split(/()/, 2)] }
  t("#{l} partition") { [s.partition(/b/), s.rpartition(/b/)] }
  t("#{l} =~") { [s =~ /b/, /b/ =~ s, s =~ /\w/, s !~ /b/] }
  t("#{l} []") { [s[/b/], s[/\w+/], s[/\W+/], s[/[^a]+/], s[/(.)(.)/, 2]] }
  t("#{l} classes") { [s[/[[:alpha:]]+/], s[/[[:print:]]+/], s[/[[:graph:]]+/], s[/[[:word:]]+/], s[/[[:punct:]]+/], s[/\S+/]] } if l != "bin"
  t("#{l} boundaries") { [s.gsub(/\b/, "|"), s.gsub(/\B/, "|")] } if l != "bin"
  t("#{l} lookbehind") { s.gsub(/(?<=.)./, "|") }
  t("#{l} ignore case") { s.gsub(/B/i, "|") }
  t("#{l} alternation") { s.gsub(/b|z|a/) { |m| m.upcase } }
  t("#{l} match") { m = s.match(/(.)(.)/); [m, m.begin(2), m.byteoffset(2), m.pre_match, m.post_match, m[1], m.to_a, m.string] }
  t("#{l} named") { m = /(?<x>.)(?<y>.)/.match(s); [m[:y], m.names, m.offset(:y)] }
  t("#{l} registers") { s =~ /.\z/; [$~, $~.begin(0), $`, $&, $'] }
  t("#{l} match?") { [s.match?(/\A.\z/), s.match?(/\A..\z/), s.match?(/b/)] }
  t("#{l} start_with?") { [s.start_with?(/./), $&, s.start_with?(/b/)] }
  t("#{l} []=") { x = s.dup; x[/b/] = "Q"; x }
  t("#{l} slice!") { x = s.dup; [x.slice!(/b/), x] }
  t("#{l} case") { case s when /\Ab/ then 1 when /b/ then 2 else 3 end }
  t("#{l} literal of other characters") { s =~ /é/ }
end

sj = subjects["sj"]
t("ivar") { h = Holder.new(sj.dup); [h.cut, h.cut!(/b/), h.s] }
t("attr") { h = Holder.new(sj.dup); h.s.gsub(/b/) { "Z" } }
$sj = sj
t("global") { $sj.gsub(/b/) { "Z" } }
t("captured") { f = ->(re) { sj.sub(re, "Z") }; [f.(/b/), f.(/./)] }
t("boxed") { a = [sj, 1]; [a[0].sub(/b/, "Z"), a[0].gsub(/b/) { "Z" }, a[0].index(/b/), a[0] =~ /b/, a[0].scan(/./).size] }
t("dynamic") { r = Regexp.new("b"); [sj.sub(r, "Z"), sj.gsub(r) { "Z" }] }
t("grep") { ["b", sj, "\x83\x62".dup.force_encoding("Shift_JIS")].grep(/b/).size }

# many matches of a longer String, and a String written between two searches
long = ("\x83\x62b\x82\xA0" * 200).dup.force_encoding("Shift_JIS")
t("long") { [long.gsub(/b/, "").size, long.scan(/./).size, long.gsub(/b/) { "" }.bytesize, long.rindex(/b/), long.split(/b/).size, long.index(/b/, 300)] }
t("written") { x = sj.dup; r = [x.index(/b/)]; x.insert(0, "b"); r << x.index(/b/); x.setbyte(0, 97); r << x.index(/b/); r }

# the clusters of such a String are its characters, boxed or not
one = "\x83b".dup.force_encoding("Shift_JIS")
p one.grapheme_clusters.size, one.each_grapheme_cluster.to_a.size, [one, 1][0].grapheme_clusters.map(&:bytes)
