# The operators of Comparable of Time ask a <=> that the program wrote, as
# ActiveSupport does for its TimeWithZone.
class W
  include Comparable
  def initialize(t); @t=t; end
  def to_t; @t; end
  def <=>(o); @t<=>(W === o ? o.to_t : o); end
end
class Time
  def cmp2(o); W === o ? cmp1(o.to_t) : cmp1(o); end
  alias_method :cmp1, :<=>
  alias_method :<=>, :cmp2
end
t=Time.at(5); w=W.new(Time.at(6))
p t<=>w
p t<w, t<=w, t>w, t>=w, t==w
p t.between?(w,w), t.clamp(t,t)==t
p t.between?(t,w)
p w>t
p [w,t].min.equal?(t), [w,t].sort.first.equal?(t)
begin; t < 3; rescue => e; p e.class, e.message; end
