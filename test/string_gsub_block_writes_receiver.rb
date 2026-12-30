# spinel: gc-stress
# The block of gsub may write the receiver in place: CRuby copies the text
# ahead of a match once the block has run and searches on in the receiver as
# it is, and only a changed length, or any write of a String past 615 bytes,
# is RuntimeError. gsub went on in a copy taken ahead of the first search, and
# gsub! and sub! raised for a write that kept the length.
def t(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

class Holder
  attr_accessor :s
  def initialize(s) = @s = s
  def same = @s
  def str = @s.gsub("-") { @s[0] = "Z"; "-" }
  def re = @s.gsub(/-/) { @s[0] = "Z"; "-" }
  def poke = @s[0] = "Z"
end
def abc = "a-b-c".dup

t("ahead") { s = abc; [s.gsub("-") { s[0] = "Z"; "-" }, s] }
t("ahead re") { s = abc; [s.gsub(/-/) { s[0] = "Z"; "-" }, s] }
t("between") { s = abc; s.gsub("-") { s[2] = "Z"; "-" } }
t("tail") { s = abc; s.gsub("-") { s[4] = "Z"; "-" } }
t("new match") { s = abc; s.gsub("-") { s[4] = "-"; "+" } }
t("new match re") { s = abc; s.gsub(/-/) { s[4] = "-"; "+" } }
t("the match") { s = abc; s.gsub(/-/) { s[1] = "x"; "+" } }
t("replace") { s = abc; s.gsub("-") { s.replace("1-2-3"); "+" } }
t("upcase!") { s = abc; s.gsub("-") { s.upcase!; "+" } }
t("setbyte") { s = abc; s.gsub("-") { s.setbyte(0, 90); "+" } }
t("tr!") { s = abc; s.gsub(/-/) { s.tr!("c", "-"); "+" } }
t("multibyte") { s = "é-è-c".dup; s.gsub("-") { s[0] = "ü"; "+" } }
t("empty") { s = "abc".dup; s.gsub("") { s[1] = "Z"; "-" } }
t("empty re") { s = "aéc".dup; s.gsub(//) { s[1] = "è"; "-" } }
t("longer") { s = abc; s.gsub("-") { s << "Z"; "-" } }
t("longer re") { s = abc; s.gsub(/-/) { s << "Z"; "-" } }
t("shorter") { s = abc; s.gsub("-") { s.chop!; "-" } }
t("force_encoding") { s = "aé-c-".dup; r = s.gsub("-") { s.force_encoding("BINARY"); "+" }; [r, r.encoding] }

t("gsub!") { s = abc; [s.gsub!("-") { s[0] = "Z"; "-" }, s] }
t("gsub! re") { s = abc; [s.gsub!(/-/) { s[0] = "Z"; "-" }, s] }
t("gsub! setbyte") { s = abc; [s.gsub!(/-/) { s.setbyte(0, 90); "-" }, s] }
t("gsub! longer") { s = abc; [s.gsub!("-") { s << "Z"; "-" }, s] }
t("sub!") { s = abc; [s.sub!("-") { s[0] = "Z"; "+" }, s] }
t("sub! re") { s = abc; [s.sub!(/-/) { s[0] = "Z"; "+" }, s] }
t("sub! tail") { s = abc; [s.sub!(/-/) { s[4] = "Z"; "+" }, s] }
t("sub! longer") { s = abc; [s.sub!("-") { s << "Z"; "+" }, s] }
# a sub works on a copy
t("sub") { s = abc; [s.sub("-") { s[0] = "Z"; "+" }, s] }
t("sub longer") { s = abc; [s.sub("-") { s << "Z"; "+" }, s] }

t("attr") { h = Holder.new(abc); h.s.gsub("-") { h.s[0] = "Z"; "-" } }
t("attr re") { h = Holder.new(abc); h.s.gsub(/-/) { h.s[0] = "Z"; "-" } }
t("attr longer") { h = Holder.new(abc); h.s.gsub("-") { h.s << "Z"; "-" } }
t("attr longer re") { h = Holder.new(abc); h.s.gsub(/-/) { h.s << "Z"; "-" } }
t("attr !") { h = Holder.new(abc); [h.s.gsub!(/-/) { h.s[0] = "Z"; "-" }, h.s] }
t("method") { h = Holder.new(abc); h.same.gsub(/-/) { h.poke; "-" } }
t("ivar") { Holder.new(abc).str }
t("ivar re") { Holder.new(abc).re }
$g = abc
t("global") { $g.gsub("-") { $g[0] = "Z"; "-" } }
$g = abc
t("global re") { $g.gsub(/-/) { $g[0] = "Z"; "-" } }
t("element") { a = [abc]; a[0].gsub("-") { a[0][0] = "Z"; "-" } }
t("element re") { a = [abc]; a[0].gsub(/-/) { a[0][0] = "Z"; "-" } }
t("boxed") { a = [abc, 1]; a[0].gsub("-") { a[0][0] = "Z"; "-" } }
t("boxed re") { a = [abc, 1]; a[0].gsub(/-/) { a[0][0] = "Z"; "-" } }
t("boxed !") { a = [abc, 1]; [a[0].gsub!(/-/) { a[0][0] = "Z"; "-" }, a[0]] }
t("boxed sub!") { a = [abc, 1]; [a[0].sub!("-") { a[0][0] = "Z"; "+" }, a[0]] }
t("boxed pattern") { s = abc; a = ["-", 1]; s.gsub(a[0]) { s[0] = "Z"; "-" } }
t("dynamic re") { s = abc; r = Regexp.new("-"); s.gsub(r) { s[0] = "Z"; "-" } }
t("captured") { s = abc; f = -> { s[0] = "Z" }; s.gsub("-") { f.call; "-" } }
t("statement") { s = abc; s.gsub!("-") { s[0] = "Z"; "+" }; s }
t("nested") { s = abc; s.gsub("-") { s.gsub!("b", "q"); "+" } }

t("615") { s = ("a-b-c" * 123).dup; s.gsub("-") { s[0] = "Z"; "-" }[0, 6] }
t("616") { s = ("a-b-c" * 123 + "d").dup; s.gsub("-") { s[0] = "Z"; "-" }.size }
t("616 re") { s = ("a-b-c" * 123 + "d").dup; s.gsub(/-/) { s[0] = "Z"; "-" }.size }
t("616 !") { s = ("a-b-c" * 123 + "d").dup; s.gsub!(/-/) { s.setbyte(0, 90); "-" }.size }
t("616 sub!") { s = ("a-b-c" * 123 + "d").dup; s.sub!(/-/) { s[0] = "Z"; "-" }.size }
t("616 untouched") { s = ("a-b-c" * 123 + "d").dup; x = "q".dup; s.gsub("-") { x << "z"; "" }.size }

# the match registers hold what each search read
t("$~") { s = abc; r = []; s.gsub("-") { r << [$~.pre_match, $`, $']; s[0] = "Z"; "-" }; [r, $~.pre_match] }
t("$~ re") { s = abc; r = []; s.gsub(/-/) { r << [$~.pre_match, $`, $']; s[0] = "Z"; "-" }; [r, $~.pre_match] }
t("$~ !") { s = abc; r = []; s.gsub!(/-/) { r << $`; s[0] = "Z"; "+" }; [r, $~.pre_match, s] }
