# A receiver which an Array stands in for, a receiver with an each or a size
# of the program, and a beginless Range raise. CRuby answers an Enumerator,
# so the expected output is kept. E (an Enumerable object with its own each),
# a Set, a lazy Enumerator and an Array's Enumerator answer one.
require "set"

def t
  yield
  puts "no error"
rescue NoMethodError
  puts "NoMethodError"
end

class A < Array; def each = (yield 9; self); end
class B < Array; def size = 99; end
class E
  include Enumerable
  def each = (yield 1)
end
S = Struct.new(:a, :b)
[A[1, 2], B[1, 2], E.new, S.new(1, 2), Set[1, 2], [1, 2].lazy, [1, 2].each, (..5)].each do |r|
  t { r.partition }
  t { r.group_by }
end
# a chain does not pass by an each of the program
t { A[1, 2].enum_for(:partition).with_object(:m).to_a }
