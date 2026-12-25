# Lookups that a cache answers: an undef, a constant that comes later, one
# that goes, and a copy of a class
class A
  def to_s = "a"
  def hello = :hello
end
class B < A
  undef_method :hello
end
p A.new.hello, A.new.respond_to?(:hello), B.new.respond_to?(:hello)
begin
  B.new.hello
rescue NoMethodError => e
  p e.name
end
class B
  def hello = :again
end
p B.new.hello

module M
  def self.look = defined?(LATE) ? LATE : :none
end
2.times { p M.look }
M.const_set(:LATE, 1)
2.times { p M.look }
M.send(:remove_const, :LATE)
M.const_set(:OTHER, 2)
2.times { p M.look }
LATE = 3
p M.look

class K; X = 1; end
c = K.dup
p c::X, K::X
c.const_set(:Y, 2)
p c::Y, K.const_defined?(:Y)
