# A builtin's class_eval in a method, whose defs call the class's own
# methods without a receiver, in a program with a computed send of several
# arguments and a const_set of a computed name: neither writes the constant.
module Extras
  def self.add
    Time.class_eval do
      def self.build(h) = at(h["s"], h["n"])
      def build_pair = [to_i, usec]
    end
    Rational.class_eval do
      def self.build(h) = Rational(h["n"], h["d"])
    end
  end
end
Extras.add
def build(klass, h) = klass.build(h)
p build(Rational, { "n" => 3, "d" => 6 })
p build(Time, { "s" => 5, "n" => 7 }).build_pair
%w[between? clamp].each { |name| p 5.send(name, *[1, 6]) }
def forward(value, name, *args) = value.__send__(name, *args)
p forward(5, "clamp", 7, 9)
# (nor may a const_set of a computed name, which raises here)
def set_in(mod, name, value) = mod.const_set(name, value)
begin
  set_in(Extras, "lower", 1)
rescue NameError => e
  p e.message
end
