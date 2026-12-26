# gem: unf_ext 0.0.9.1
require "unf_ext"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

FORMS = [:nfc, :nfd, :nfkc, :nfkd]
UNF_N = UNF::Normalizer.new
["", "ascii only", "\u00e4\u00f6\u00fc", "a\u0308o\u0308u\u0308", "\u304c\u304e\u30d1", "\u304b\u3099", "\uff76\uff9e\uff8a\uff9f", "\uac00\ub098\ub2e4",
 "\u1100\u1161\u11a8", "\ufb01\u2460\u00bd", "\u212b\u2126", "q\u0307\u0323", "\u1e9b\u0323", "\u{1d15e}", "\u{2f800}", "\u0344", "\u2000x", "\u{1f600}!"].each do |text|
  FORMS.each { |form| try("#{form} of #{text.dump}") { r = UNF_N.normalize(text, form); [r.codepoints.map { |c| c.to_s(16) }.join(" "), r.encoding, r == text.unicode_normalize(form)] } }
end
try("a long text") { t = "Lo\u0301rem \u00edpsum \uff21 " * 2000; FORMS.map { |f| [UNF_N.normalize(t, f).bytesize, UNF_N.normalize(t, f) == t.unicode_normalize(f)] } }
try("unknown form") { UNF_N.normalize("a", :nfx) }
try("nil") { UNF_N.normalize(nil, :nfc) }
try("a zero byte") { UNF_N.normalize("a\0b", :nfc) }
try("one argument") { UNF_N.normalize("a") }
try("invalid bytes") { UNF_N.normalize("a\xffb", :nfc).bytes }
class Path
  def initialize(s) = @s = s
  def to_str = @s
end
try("to_str") { UNF_N.normalize(Path.new("a\u0308"), :nfc) }
try("a frozen source is kept") { s = "e\u0301".freeze; [UNF_N.normalize(s, :nfc), s.length] }
class Folding < UNF::Normalizer
  def normalize(text, form = :nfkc) = super(text, form).downcase
end
try("a subclass") { Folding.new.normalize("\uff21\uff22C") }
try("many of them") { Array.new(50) { |i| UNF::Normalizer.new.normalize("a\u0308" * i, :nfc).length }.sum }
