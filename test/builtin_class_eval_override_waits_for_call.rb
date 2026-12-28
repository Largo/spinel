# A class_eval in a method that gives Rational, Complex, Regexp or Proc a method they already have: until the method
# runs, and in a program where it never does, a call reaches the builtin one. Two classes may get the same names, and a
# `private def` there is private.
def patch
  Rational.class_eval do
    def to_s = "R"
    def inspect = "RI"
    def ==(o) = "eqr"
    def abs = "ra"
    def to_f = 77
    def hash = 5
    def tag = "T#{numerator}#{shared}"
    private def shared = :ps
  end
  Regexp.class_eval do
    def to_s = "X"
    def inspect = "XI"
    def ==(o) = true
    private def shared = :px
    def tag = shared
  end
  Complex.class_eval do
    def to_s = "C"
    def abs = "ca"
  end
  Proc.class_eval do
    def to_s = "P"
    def arity = 77
    private def shared = :pp
    def twice = [call(1), shared]
  end
end
def never
  Rational.class_eval do
    def numerator = 9
    def <=>(o) = 7
    def coerce(o) = [o, 7]
  end
  Proc.class_eval do
    def call(*) = 7
    def curry(*) = 7
  end
  Regexp.class_eval do
    def source = "never"
  end
end
class Foo
  def tag = :foo
end
def t
  r = yield
  p r.is_a?(String) ? r[0, 9] : r
rescue NoMethodError => e
  puts e.message[/\w+ method .\w+./]
end
def show(x)
  t { x.to_s }
  t { x.inspect }
  t { "#{x}" }
  t { [x].inspect }
  t { x == 3 }
  t { x == x }
  t { x.tag }
end
def all
  a, b, c, d = Rational(1, 2), /a/, Complex(3, 4), proc { |q| q }
  t { a.to_s }; t { b.to_s }; t { c.to_s }; t { d.to_s }
  t { a.inspect }; t { b.inspect }; t { c.inspect }; t { d.inspect }
  t { a.abs }; t { c.abs }; t { d.arity }; t { a.to_f }
  t { a == Rational(1, 2) }; t { b == /b/ }; t { c == c }
  t { a.tag }; t { b.tag }; t { d.twice }
  t { a.numerator }; t { b.source }; t { a <=> 1 }; t { a.coerce(2) }; t { d.call(3) }; t { d.curry[4] }
  [a, b, c, d, 5, "s"].each { |x| show(x) }
  t { Foo.new.tag }
  p a, b
  p a.respond_to?(:tag), d.respond_to?(:twice), a.respond_to?(:shared), a.respond_to?(:to_s)
end
never if ARGV[0]
all
puts "--"
patch
all
