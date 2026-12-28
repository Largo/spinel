require_relative "operator_ids"

class Money
  attr_reader :cents
  def initialize(cents) = @cents = cents
  def +(other) = Money.new(@cents + other.cents)
  def -(other) = Money.new(@cents - other.cents)
  def inspect = "#<Money #{@cents}>"
end

O = OperatorIds
p O.each(17, 5), O.each(1.5, 0.5), O.each(Rational(1, 3), 2)
p O.bits(12, 10)
p O.chosen(8, 3, false), O.chosen(8, 3, true), O.chosen([1, 2], [2], true)
p O.chosen(Money.new(5), Money.new(3), false), O.chosen(Money.new(5), Money.new(3), true)
p O.same
p O.op?(:/), O.op?(:*), O.op?(:"/ ")
p O.takes?(5), O.takes?("x"), O.takes?(Money.new(1)), O.takes?(nil)
begin
  O.chosen(nil, 1, false)
rescue NoMethodError => e
  puts e.message
end
p :+, %i[- * / % < >], { "+": 1 }
