# method(name) with a computed name, on self in a module_function method: the module's own functions.
module Calc
  TABLE = { "abs" => :mabs, "neg" => :mneg, "add" => :madd }
  REG = {}

  module_function

  def mabs(x) = x.abs
  def mneg(x) = -x
  def madd(a, b = 10) = a + b
  def register = TABLE.each { |n, f| REG[n] = method(f) }
  def get(f) = method(f)
  def own(f) = self.method(f)
end

class User
  include Calc
  def twice(n) = mabs(n) * 2
end

Calc.register
p Calc::REG["abs"].call(-3)
p Calc::REG["neg"].call(4)
p Calc::REG["add"].call(1), Calc::REG["add"].call(1, 2)
%i[mabs mneg].each { |n| p Calc.get(n).call(-7), Calc.own(n).arity }
p User.new.twice(-4)
begin
  Calc.get([:nothing].first)
rescue NameError => e
  p e.class, e.name
end
