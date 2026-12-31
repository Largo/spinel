# clamp asks <=> about the upper bound only where the receiver is above the lower one
class Time
  def <=>(o) = (p [to_i, o.to_i]; to_i - o.to_i)
end
t = Time.at(5)
p t.clamp(Time.at(5), Time.at(9)).equal?(t)
p t.clamp(Time.at(4), Time.at(9)).equal?(t)
p t.clamp(Time.at(6), Time.at(9)).to_i, t.clamp(Time.at(1), Time.at(2)).to_i
p t.clamp(Time.at(5)..).equal?(t), t.clamp(..Time.at(5)).equal?(t)

class String
  def <=>(o) = (p [size, o.size]; size - o.size)
end
p "aa".clamp("bb", "cccc"), "aa".clamp("b", "cccc"), "a".clamp("bb", "cc")
begin; "a".clamp("bbb", "cc"); rescue => e; p e.message; end
