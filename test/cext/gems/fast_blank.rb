# gem: fast_blank 1.0.1
# A pure Ruby blank? ahead of the extension's, as active_support has one.
class String
  def blank? = raise(NotImplementedError)
  def blank2? = /\A[[:space:]]*\z/ === self
end
require "fast_blank"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

["", " ", "\r\n", "\r\n\v\f\r\s\u0085", "\t \n", " x ", "x", "\0", " \0 ", "\u00a0", "\u3000 \u2003", "\u200b", "\u180e", "\u3042", "\u{1f600}"].each do |s|
  try(s.dump) { [s.blank?, s.blank_as?] }
end
try("every character") do
  differ = []
  as = []
  blank = []
  (0..0xffff).each do |i|
    next if i.between?(0xd800, 0xdfff)
    c = [i].pack("U")
    differ << i if c.blank_as? != c.blank2?
    as << i if c.blank_as?
    blank << i if c.blank?
  end
  [differ, as, blank]
end
try("strip") { (0..127).reject { |i| c = i.chr; c.strip.empty? == c.blank? } }

try("binary") { ["\xa0".b, "\x85".b, " \xff".b, "".b].map { |s| [s.blank?, s.blank_as?] } }
try("latin 1") { ["\xa0", " \x85", "\xfc"].map { |s| s = s.dup.force_encoding("ISO-8859-1"); [s.blank?, s.blank_as?] } }
try("utf-16") { [" \u3000\n", " a", "", "\u{1f600}"].map { |s| s = s.encode("UTF-16LE"); [s.blank?, s.blank_as?] } }
try("euc-jp") { ["\u3000", " \n", " \u3042"].map { |s| s = s.encode("EUC-JP"); [s.blank?, s.blank_as?] } }
try("broken") { " \xff".blank? }
try("broken, seen too late") { "a\xff".blank_as? }
try("cut short") { "\xe3\x80".blank_as? }

try("frozen") { [" ".freeze.blank?, "a".freeze.blank_as?] }
class Name < String
end
try("subclass") { [Name.new(" ").blank?, Name.new("n").blank_as?] }
try("respond_to?") { ["".respond_to?(:blank?), "".respond_to?(:blank_as?), :a.respond_to?(:blank_as?)] }
try("send") { [" ".public_send(:blank?), " x".send(:blank_as?)] }
try("map") { ["", "a", " "].map(&:blank?) }
try("reject") { ["", "a", " ", "b"].reject(&:blank?) }
try("a slice") { s = "a   b"; [s[1, 3].blank?, s[1..].blank?] }
try("arguments") { "".blank?(1) }
try("a symbol") { :a.blank_as? }
try("large") { s = " " * 1_000_000; [s.blank?, (s + "x").blank?, (s + "x").blank_as?] }
