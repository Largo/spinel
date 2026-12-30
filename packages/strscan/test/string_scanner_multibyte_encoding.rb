# A StringScanner reads a String in another encoding by its characters, and a
# pattern of an encoding that cannot be joined with the String's raises.
require "strscan"

SJ = "\x83\x62b\x82\xa0b".dup.force_encoding("Shift_JIS")
EU = "a\xa4\xa2b\xa4\xa4".dup.force_encoding("EUC-JP")
L1 = "a\xe9b".dup.force_encoding("ISO-8859-1")

def show(v)
  case v
  when String then "#{v.b.inspect}/#{v.encoding}"
  when Array then "[" + v.map { |x| show(x) }.join(", ") + "]"
  else v.inspect
  end
end

def try(label)
  puts "#{label}: #{show(yield)}"
rescue EncodingError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

a = "\x82\xa0".dup.force_encoding("Shift_JIS")
[["sjis", SJ], ["euc", EU], ["latin1", L1], ["binary", "a\xffb".b], ["utf8", "aéb日b"]].each do |name, str|
  try("#{name} scan_until") { ss = StringScanner.new(str); [ss.scan_until(/b/), ss.pos, ss.charpos, ss.pre_match, ss.post_match, ss.rest] }
  try("#{name} scan_until with a String") { ss = StringScanner.new(str); [ss.scan_until("b"), ss.pos, ss.charpos] }
  try("#{name} scan each") { ss = StringScanner.new(str); r = []; while (c = ss.scan(/./)); r << c << ss.pos; end; r }
  try("#{name} getch each") { ss = StringScanner.new(str); r = []; while (c = ss.getch); r << c << ss.pos << ss.charpos; end; r }
  try("#{name} a Regexp made from a String") { ss = StringScanner.new(str); [ss.scan_until(Regexp.new(a)), ss.pos, ss.matched] }
  try("#{name} a UTF-8 Regexp") { ss = StringScanner.new(str); [ss.scan_until(/é/), ss.pos] }
  try("#{name} a UTF-8 String") { ss = StringScanner.new(str); [ss.scan_until("é"), ss.pos] }
  try("#{name} a String in Shift_JIS") { ss = StringScanner.new(str); [ss.scan(a), ss.pos] }
  try("#{name} anchors") { ss = StringScanner.new(str); ss.getch; [ss.scan(/\Ab/), ss.check(/^./), ss.scan(/\G./), ss.scan(/(?<=b)./)] }
  try("#{name} fixed anchors") { ss = StringScanner.new(str, fixed_anchor: true); ss.getch; [ss.scan(/\Ab/), ss.scan(/^./), ss.scan(/(?<!b)b/), ss.scan(/(?<=b)./), ss.pos] }
  try("#{name} from inside a character") { ss = StringScanner.new(str); ss.get_byte; [ss.scan(/./), ss.pos, ss.scan_until(/b/), ss.getch, ss.pos] }
  try("#{name} groups") { ss = StringScanner.new(str); [ss.scan(/(?<x>.)(?<y>.)?/), ss[:x], ss["y"], ss.captures, ss.values_at(0, 1)] }
  try("#{name} lengths") { ss = StringScanner.new(str); [ss.exist?(/b/), ss.match?(/../), ss.skip(/./), ss.skip_until(/b/), ss.rest_size] }
end

ss = StringScanner.new(SJ)
ss.getch
try("raises") { ss.scan(/é/) }
p ss.matched?, ss.pos
ss.getch
try("raises") { ss.scan("é") }
p ss.matched?, ss.pos

# charpos counts again after force_encoding
ss = StringScanner.new("\u00e9ab".dup)
ss.pos = 4
p ss.charpos
ss.string.force_encoding("Shift_JIS")
p ss.charpos
ss.string.force_encoding("UTF-8")
p ss.charpos
