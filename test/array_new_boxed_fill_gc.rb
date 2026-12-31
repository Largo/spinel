# spinel: gc-stress
# Array.new(n, value): the box made for a Range, a Rational or a Complex is a
# cell of its own, held by nothing else while the Array is allocated.
S = Struct.new(:v)
def literal = Array.new(12, (1..3))
def variable
  r = 4..6
  Array.new(3, r)
end
def rational(n) = Array.new(n, 3r / 4)
def complex = Array.new(2, Complex(1, 2))
def float_range = Array.new(2, 0.5..1.5)
def string_range = Array.new(2, "a".."c")
def struct = Array.new(2, S.new(1))
def mixed(x) = Array.new(2, x)
def held(h)
  h[:k] = Array.new(2, 1..2)
  h
end
p literal, literal.max, variable, rational(3), complex, float_range, string_range, struct
p mixed(1..2), mixed("s#{1}"), mixed(:a), mixed(nil), mixed([1])
p held({ a: [3r] })
