# A Class value read out of an Array has no #to_i and no #[] of Class's own:
# the NoMethodError, where the read answered 0 and nil.
class Acc; end
class Idx
  def self.[](i) = "idx#{i}"
  def self.to_i = 42
end
S = Struct.new(:a)
def f(r) = r.to_i
def g(r) = r[1]
def m(r) = r.to_a
def k(r, m) = r.__send__(m)
def l(r, m, a) = r.__send__(m, a)
def try(x) = p(yield(x)) rescue puts("#{$!.class}: #{$!.message}")
[Acc, Idx, Comparable, "12", 3, nil].each { |x| try(x) { |y| f(y) } }
[Acc, Idx, Comparable, "12", 3, [1, 2], { 1 => 2 }].each { |x| try(x) { |y| g(y) } }
[Acc, [1], nil].each { |x| try(x) { |y| m(y) } }
[Acc, Idx, "12", 3].each { |x| try(x) { |y| k(y, :to_i) } }
[Acc, Idx, "12", 3].each { |x| try(x) { |y| l(y, :[], 1) } }
s = [S, 1].first
p s[4].a rescue puts "#{$!.class}: #{$!.message}"
a = [Array, 1].first
p a[4] rescue puts "#{$!.class}: #{$!.message}"
