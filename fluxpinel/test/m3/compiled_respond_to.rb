# respond_to? with a literal name keeps its answer in compiled code until a method changes.
class Plain
  def shown = 1
  def initialize = @x = 1
  private def hidden = 2
  protected def guarded = 3
end
class Missing < Plain
  def respond_to_missing?(name, all) = name == :ghost || (all && name == :secret)
  def method_missing(name, *) = name == :ghost ? :boo : super
end
class Own < Plain
  def respond_to?(name, all = false) = name == :shown ? :own : super
end
module Extra
  def extra = 5
end

def ask(o) = [o.respond_to?(:shown), o.respond_to?(:hidden), o.respond_to?(:guarded), o.respond_to?(:ghost), o.respond_to?(:extra),
              o.respond_to?(:secret), o.respond_to?(:to_s), o.respond_to?(:each), o.respond_to?(:to_str), o.respond_to?(:nil?)]
def deep(o) = [o.respond_to?(:hidden, true), o.respond_to?(:secret, true), o.respond_to?(:puts, true), o.respond_to?(:puts, false)]
def show(l) = l.map { |a| a.map { |x| x == true ? 1 : x == false ? 0 : x }.join }

objects = [Plain.new, Missing.new, Own.new, Plain, 1, "s", :s, [1], { a: 1 }, nil, 1..2, 2.5, true, Time.at(0), /x/, $stdout, proc {}, BasicObject]
r = nil
40.times { r = objects.map { |o| ask(o) } }
puts show(r)
40.times { r = objects.map { |o| deep(o) } }
puts show(r)

late = Plain.new
def extra?(o) = o.respond_to?(:extra)
40.times { extra?(late) }
p extra?(late)
late.extend(Extra)
p extra?(late), extra?(Plain.new)
class Plain
  def extra = 6
end
p extra?(late), extra?(Plain.new), extra?(Own.new)
class Plain
  undef extra
end
p extra?(late), extra?(Plain.new), extra?(Own.new)
class Plain
  private def shown = 1
end
p ask(Plain.new)[0], ask(Own.new)[0]
class Integer
  def extra = 7
end
p extra?(1), extra?("s")
class Object
  def respond_to_missing?(name, all) = name == :everyone
end
def every?(o) = o.respond_to?(:everyone)
p [Plain.new, 1, "s", nil].map { |o| every?(o) }, [Missing.new].map { |o| every?(o) }
40.times { every?(1) }
class Object
  remove_method :respond_to_missing?
end
p [Plain.new, 1, "s", nil].map { |o| every?(o) }

# a String names it, and an answer that is not true or false
def named(o, n) = o.respond_to?(n)
40.times { r = [named("s", "size"), named("s", :size), named(1, "nope"), named(Own.new, :shown)] }
p r
class Truthy
  def respond_to_missing?(name, all) = name == :a ? 5 : nil
end
40.times { r = [Truthy.new.respond_to?(:a), Truthy.new.respond_to?(:b)] }
p r
