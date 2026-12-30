# A String method called on what a method returns, with an argument that
# grows that String past its capacity, so that its bytes move: the method
# sees the grown String, and changes that one. The receiver runs first, then
# the arguments, and the bytes are read only after them. Read beside such an
# argument, in one C call, they were the old ones where C takes the left
# argument first (clang), and `prepend` lost the growth under gcc too.
class K
  attr_accessor :a
  def initialize(a = +"abc") = (@a = a)
  def it = (@n = 1; @a)
  def run1 = it.sub!("a", (@a << "x" * 300; "Z"))
  def run2 = it.prepend((@a << "x" * 300; "Z"))
  def run3 = it.insert((@a << "x" * 300; 1), "Q")
  def run4 = it.replace((@a << "x" * 300; "Z"))
  def run5 = it.tr!("a", (@a << "x" * 300; "Z"))
  def run6 = (it + (@a << "x" * 300; "Z")).size
  def run7 = it.index("x", (@a << "x" * 300; 2))
  def run8 = it.start_with?("abcx", (@a << "x" * 300; "Z"))
  def run9 = it[(@a << "x" * 300; 100)]
  def runa = it == (@a << "x" * 300; "abc" + "x" * 300)
  def runb = it.gsub("x", (@a << "x" * 300; "")).size
  def runc = it.setbyte((@a << "x" * 300; 200), (@a << "y" * 300; 65))
  def rund = it.concat((@a << "x" * 300; "Z"), @a[0, 2]).size
  def rune = (it[1] = (@a << "x" * 300; "Z"))
  def runf = (it.sub!("a") { @a << "x" * 300; "Z" } rescue 1)
  def rung = it.slice!((@a << "x" * 300; 1), (@a << "y"; 200)).size
  def runh = it.casecmp((@a << "x" * 300; "ABC" + "X" * 300))
  def runi = it.include?((@a << "x" * 300; "xxxx"))
  def runj = it.count((@a << "x" * 300; "x"))
  def runk = it.ljust((@a << "x" * 300; 310), "z").size
  def runl = it * (@a << "x"; 2)
  def runm = it.byteslice((@a << "x" * 300; 1), 302).size
end
k = K.new; r = k.run1; p [:run1, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.run2; p [:run2, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.run3; p [:run3, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.run4; p [:run4, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.run5; p [:run5, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.run6; p [:run6, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.run7; p [:run7, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.run8; p [:run8, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.run9; p [:run9, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.runa; p [:runa, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.runb; p [:runb, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.runc; p [:runc, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.rund; p [:rund, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.rune; p [:rune, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.runf; p [:runf, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.rung; p [:rung, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.runh; p [:runh, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.runi; p [:runi, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.runj; p [:runj, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.runk; p [:runk, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.runl; p [:runl, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
k = K.new; r = k.runm; p [:runm, r.is_a?(String) ? [r.size, r[0, 8]] : r, k.a.size, k.a[0, 6]]
