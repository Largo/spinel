require_relative "api_numbers"
N = ApiNumbers

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
class Numbery
  def to_int = 7
  def to_f = 7.5
  def to_s = "9"
end
class Badly
  def to_int = "x"
end
BIG = 2**70

try("Integer") { [N.Integer(5), N.Integer(2.9), N.Integer("0x1f"), N.Integer(" 12 "), N.Integer(BIG), N.Integer(Numbery.new), N.Integer("1_000"), N.Integer(Rational(7, 2))] }
["", "x", "1x", "1__0", nil, [], :a, Float::NAN, Float::INFINITY].each { |v| try("Integer #{v.inspect}") { N.Integer(v) } }
try("Float") { [N.Float(5), N.Float(2.5), N.Float("1e3"), N.Float(BIG), N.Float(" 1.5 "), N.Float(Rational(1, 4)), N.Float("0x1p3")] }
["", "x", "1.5x", "1.", nil, [], :a].each { |v| try("Float #{v.inspect}") { N.Float(v) } }
try("to_int") { [N.to_int(5), N.to_int(2.9), N.to_int(BIG), N.to_int(Numbery.new), N.to_int(Rational(7, 2))] }
[nil, "5", true, [], Badly.new].each { |v| try("to_int #{v.class}") { N.to_int(v) } }
try("to_float") { [N.to_float(5), N.to_float(2.5), N.to_float(BIG), N.to_float(Rational(1, 4))] }
[nil, "5", true, :a].each { |v| try("to_float #{v.inspect}") { N.to_float(v) } }
try("check_to_int") { [N.check_to_int(5), N.check_to_int(2.9), N.check_to_int("5"), N.check_to_int(nil), N.check_to_int(Numbery.new), N.check_to_int(Badly.new)] }
try("check_to_float") { [N.check_to_float(5), N.check_to_float(2.5), N.check_to_float("5"), N.check_to_float(nil), N.check_to_float(Rational(1, 2))] }

try("int2inum") { [0, 1, -1, 2**62, -(2**62) - 1, 2**63 - 1, -(2**63)].map { |n| N.int2inum(n) == n } }
try("int2big") { [N.int2big(5), N.int2big(-1), N.int2big(2**62) == 2**62, N.uint2big(7), N.uint2big(2**64 - 1) == 2**64 - 1] }
[[1, "a"], ["a", nil], [[], 5], [1, 2.5], [nil, Numbery], [1, :b]].each { |a, b| try("cmperr #{a.inspect} #{b.inspect}") { N.cmperr(a, b) } }
try("uint2inum") { [0, 1, 2**62, 2**63, 2**64 - 1].map { |n| N.uint2inum(n) == n } }
["12", "-12", "0x1f", "0b11", "017", "1_000", " 5", "z", "", "12x", "9" * 30, "+3", "0o7"].each do |s|
  [10, 16, 2, 8, 0, 36, -10].each do |base|
    [false, true].each do |strict|
      try("inum #{s.inspect} #{base} #{strict}") { [N.str_to_inum(s, base, strict), N.cstr_to_inum(s, base, strict)] }
    end
  end
  [10, 2, 0].each { |base| try("cstr2inum #{s.inspect} #{base}") { N.cstr2inum(s, base) } }
end
try("inum null") { N.str_to_inum("1\0002", 10, true) }
try("inum null loose") { N.str_to_inum("1\0002", 10, false) }
try("inum base") { N.str_to_inum("1", 37, false) }
try("inum base 1") { N.str_to_inum("1", 1, true) }
try("dbl2big") { [N.dbl2big(1.9), N.dbl2big(-1.9), N.dbl2big(1e30), N.dbl2big(0.0)] }
try("dbl2big NaN") { N.dbl2big(Float::NAN) }
try("dbl2big Infinity") { N.dbl2big(-Float::INFINITY) }
try("big2str") { [N.big2str(BIG, 10), N.big2str(-BIG, 16), N.big2str(BIG, 36)] }
try("big2str base") { N.big2str(BIG, 37) }
try("big2dbl") { [N.big2dbl(BIG), N.big2dbl(-BIG)] }
try("float_value") { [N.float_value(1.5), N.float_value(1e300)] }
["1.5", " 2.5", "1e3", "x", "", "1.5x", "1_0.5", "-0.0", ".5", "5.", "0x1p3", "1e", "1e400"].each do |s|
  try("cstr_to_dbl #{s.inspect}") { N.cstr_to_dbl(s, false) }
  try("cstr_to_dbl! #{s.inspect}") { N.cstr_to_dbl(s, true) } unless ["x", "", "1.5x", "1e"].include?(s)   # CRuby crashes on these
end
try("cmpint") { [N.cmpint(1, 1, 2), N.cmpint(-5, 1, 2), N.cmpint(0, 1, 2), N.cmpint(BIG, 1, 2), N.cmpint(-BIG, 1, 2), N.cmpint(1.5, 1, 2), N.cmpint(-0.5, 1, 2), N.cmpint(0.0, 1, 2)] }
try("cmpint nil") { N.cmpint(nil, 1, "x") }
try("cmpint nil nil") { N.cmpint(nil, "a", nil) }
try("cmpint type") { N.cmpint("x", 1, 2) }
try("big_cmp") { [N.big_cmp(BIG, BIG), N.big_cmp(BIG, 1), N.big_cmp(-BIG, 1), N.big_cmp(BIG, 1.5), N.big_cmp(BIG, "x")] }

try("Rational") { [N.Rational(3, 6), N.Rational(1, -2), N.Rational(4, 2)] }
try("Rational zero") { N.Rational(1, 0) }
try("rational parts") { r = Rational(3, 4); [N.rational_num(r), N.rational_den(r)] }
try("Complex") { c = N.complex_new(1, 2.5); [c, N.complex_real(c), N.complex_imag(c)] }

try("numwords") { [0, 1, 255, 256, -1, -256, 2**64 - 1, 2**64, BIG].map { |n| [N.absint_numwords(n, 8), N.absint_numwords(n, 32), N.absint_numwords(n, 1), N.absint_numwords(n, 7)] } }
bytes = "\x01\x02\x03\x84\x05\x06\x07\xff\x09\x0a\x0b\x0c\x0d\x0e\x0f\xf0".b
[1, 2, 4, 8].each { |w| try("unpack #{w}") { N.integer_unpack(bytes, w) } }
try("unpack one") { [N.integer_unpack("\x80", 1), N.integer_unpack("\x7f", 1), N.integer_unpack("", 1), N.integer_unpack("\0\0", 2)] }
[0, 1, -1, 255, 256, -256, BIG, -BIG].each { |n| [1, 9].each { |w| [false, true].each { |t| try("pack #{n} #{w} #{t}") { N.integer_pack(n, w, t) } } } }
# least word first is 2, most 1; low byte first 0x20, high 0x10, the machine's 0x40; two's complement 0x80
[0x05060708090a, -0x05060708090a, -1, -(2**64), -(2**64) - 1, 2**64 - 1, 2**64].each do |n|
  [0x22, 0x21, 0x12, 0x11, 0x42, 0x41].each { |f| [f, f | 0x80].each { |g| try("pack #{n} #{g}") { N.integer_pack_by(n, 2, 4, g) } } }
end
[-128, -129, -255, -256, -257, 255, 256].each { |n| try("pack edge #{n}") { [N.integer_pack_by(n, 1, 1, 0xc2), N.integer_pack_by(n, 1, 1, 0x92), N.integer_pack_by(n, 1, 1, 0x42), N.integer_pack_by(n, 1, 8, 0xc0)] } }
try("pack Float") { N.integer_pack_by(5.7, 1, 8, 0x42) }
["5", nil].each { |v| try("pack #{v.inspect}") { N.integer_pack_by(v, 1, 8, 0x42) } }
[[2, 1, 0x20], [1, 2, 0], [1, 1, 0], [1, 2, 0x30], [1, 2, 0x70], [2, 1, 0x23], [1, 0, 0x22], [1, 1, 0x1022], [1, 1, 0x222], [1, 1, 0x122], [1, 1, 0x422]].each do |a|
  try("pack flags #{a}") { N.integer_pack_by(5, *a) }
  try("unpack flags #{a}") { N.integer_unpack_by("\x05\x06", *a) }
end

[0, 1, -1, 1000, 40_000, 65_535, 65_536, 2**31 - 1].each { |n| try("c types #{n}") { N.c_types(n) } }
try("c types large") { N.c_types(2**31) }
try("c types type") { N.c_types("1") }
