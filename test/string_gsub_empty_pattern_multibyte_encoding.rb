# An empty String pattern of gsub matches ahead of each character. With a
# block it stepped over one byte of a String in a multibyte encoding, and the
# value of the block went between the bytes of a character.
def t(label)
  r = yield
  puts "#{label}: #{r.inspect} #{r.encoding rescue nil}"
rescue Encoding::CompatibilityError => e
  puts "#{label}: #{e.message}"
end

class Holder
  attr_accessor :text
  def initialize(text) = @text = text
  def dash = @text.gsub("") { "-" }
end

subjects = {
  "eucjp" => "b\u3042".encode("EUC-JP"),
  "sjis" => "\u8868b\u3042".encode("Shift_JIS"),
  "gb18030" => "a\u{1F600}\u3042".encode("GB18030"),
  "euckr" => "\uD55Cz".encode("EUC-KR"),
  "utf16" => "a\u3042".encode("UTF-16LE"),
  "latin" => "a\u00e9".encode("ISO-8859-1"),
  "binary" => "a\u00e9".b,
  "utf8" => "a\u00e9\u3042",
  "ascii" => "ab".encode("EUC-JP"),
  "none" => "".encode("EUC-JP"),
}
subjects.each do |l, s|
  dash = l == "utf16" ? "-".encode("UTF-16LE") : "-"
  t("#{l} block") { s.gsub("") { dash } }
  t("#{l} index") { n = 0; s.gsub("") { n += 1; dash * n } }
  t("#{l} string") { s.gsub("", dash) }
  t("#{l} hash") { s.gsub("", { "" => dash }) }
  t("#{l} hash proc") { s.gsub("", Hash.new { dash }) }
  t("#{l} bang") { x = s.dup; [x.gsub!("") { dash }, x] }
  t("#{l} sub") { s.sub("") { dash } }
  t("#{l} sub!") { x = s.dup; [x.sub!("") { dash }, x] }
  t("#{l} enumerator") { s.gsub("").with_index { |_, i| i.even? ? dash : dash + dash } }
  t("#{l} scan") { s.scan("").size }
  t("#{l} scan block") { n = 0; s.scan("") { n += 1 }; n }
  t("#{l} split") { s.split("") }
end

pat = "".dup
t("variable") { subjects["eucjp"].gsub(pat) { "-" } }
box = [subjects["sjis"], "", 1]
t("boxed") { box[0].gsub(box[1]) { "-" } }
t("ivar") { Holder.new(subjects["sjis"]).dash }
t("attr") { h = Holder.new(subjects["eucjp"]); h.text.gsub("") { "-" } }
t("incompatible") { subjects["eucjp"].gsub("") { "\u3042" } }
