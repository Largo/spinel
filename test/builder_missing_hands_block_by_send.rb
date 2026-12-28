# A method_missing that hands its block to an instance_eval through a send of the name.
class Bld
  def initialize; @out = []; end
  def method_missing(n, *a, &b)
    @out << n.to_s
    send(:instance_eval, &b) if b
    self
  end
  def respond_to_missing?(*) = true
  def out; @out.join(","); end
end
b = Bld.new
b.top { mid.low; last }
b.end_of { one { two } }
puts b.out
