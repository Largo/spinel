# A Time whose <=> the program wrote (ActiveSupport wraps it so): the
# operators of Comparable ask that <=>.
class Stamp
  attr_reader :t
  def initialize(t)
    @t = t
  end
end

class Time
  alias_method :plain_cmp, :<=>
  def <=>(other)
    other.is_a?(Stamp) ? plain_cmp(other.t) : plain_cmp(other)
  end
end

a = Time.at(1)
s = Stamp.new(Time.at(2))
p a <=> s
p a < s, a > s, a <= s, a >= s
p a == s, a != s
p a == Stamp.new(Time.at(1))
p a.between?(Time.at(0), s)
p a.clamp(Time.at(0), s).equal?(a)
p Time.at(5).clamp(Time.at(0), s).equal?(s)
p a < Time.at(3), a == Time.at(1), a != Time.at(1)
p [Time.at(5), a].max == Time.at(5)
begin
  a < 3
rescue ArgumentError => e
  puts e.message
end
