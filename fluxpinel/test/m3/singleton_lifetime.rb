# The singleton class of an object goes with the object, and stays as long as
# anything can still reach it: the object, a value of the class, a Method, a
# Proc made in one of its methods, a clone, a constant in its body.

module Loud
  def shout = "#{text.upcase}!"
end

module Quiet
  def whisper = text.downcase
end

class Note
  attr_reader :text
  def initialize(text) = @text = text
end

def churn(n = 300)
  n.times do |i|
    o = Note.new("churn #{i}")
    o.extend(i.even? ? Loud : Quiet)
    o.define_singleton_method(:nr) { i }
    def o.twice = text * 2
    raise "wrong nr" unless o.nr == i && o.twice == "churn #{i}churn #{i}"
    raise "wrong ancestors" unless o.singleton_class.include?(i.even? ? Loud : Quiet)
    raise "wrong methods" unless o.singleton_methods(false).sort == %i[nr twice]
  end
  GC.start
end

# the finalizers tell that the objects are freed
freed = 0
make = lambda do
  50.times do |i|
    o = Note.new("x" * 100)
    o.define_singleton_method(:me) { o }
    o.singleton_class.instance_variable_set(:@back, o)
    ObjectSpace.define_finalizer(o, proc { freed += 1 })
  end
  nil
end
make.call
churn
churn
puts "freed: #{freed >= 45}"

# a value of the singleton class keeps the object
def class_of_new(text)
  o = Note.new(text)
  o.extend(Loud)
  o.singleton_class
end
k = class_of_new("kept by its class")
churn
puts k.attached_object.shout, k.singleton_class?, k.include?(Loud)
held = [class_of_new("in an array"), { class_of_new("a key") => 1 }]
churn
puts held[0].attached_object.shout, held[1].keys[0].attached_object.shout
k.class_eval { def late = "late #{text}" }
puts k.attached_object.late

# a Method, an UnboundMethod, a Proc
def methods_of_new
  o = Note.new("method")
  def o.hello(n) = "hello #{n} from #{text}"
  def o.block = -> { "block in #{text}" }
  o.define_singleton_method(:outer) { proc { self.text + " proc" } }
  [o.method(:hello), o.block, o.outer, o.method(:hello).unbind, o.singleton_class.instance_method(:hello)]
end
m, b, pr, un, im = methods_of_new
churn
puts m.call(1), b.call, pr.call, m.receiver.text, m.owner.singleton_class?
puts un.name, im.name, un.owner.attached_object.text, im.owner.attached_object.text

# a clone goes on without its origin, also with a prepend in the origin
def clones
  o = Note.new("origin")
  o.extend(Loud)
  o.define_singleton_method(:tag) { "tag of #{text}" }
  c = o.clone
  pre = Note.new("prepended")
  pre.singleton_class.prepend(Module.new { def text = "<#{super}>" })
  def pre.own = "own #{text}"
  [c, pre.clone, pre.clone.clone]
end
c, d, e = clones
churn
puts c.tag, c.shout, d.text, d.own, e.text, e.own

# a body with a constant, a class and a nested singleton body
def with_body
  o = Note.new("body")
  class << o
    LIMIT = 3
    class Inner
      def limit = LIMIT
    end
    @count = 7
    class << self
      attr_reader :count
    end
    def inner = Inner.new
    def limit = LIMIT
    attr_accessor :color
  end
  o.color = "red"
  o
end
o = with_body
inner = with_body.inner
churn
puts o.limit, o.inner.limit, o.singleton_class.count, o.color, inner.limit

# a method taken from a singleton class
def moved
  a = Note.new("a")
  def a.where = "where #{text}"
  a.define_singleton_method(:again, a.method(:where))
  a
end
a = moved
churn
puts a.again

# a super through the modules
z = Note.new("zed")
z.extend(Loud)
def z.shout = "(#{super})"
churn
puts z.shout

# Arrays, Hashes, Strings
arr = [1, 2]
def arr.sum = "mine"
h = { a: 1 }
h.extend(Module.new { def [](k) = "for #{k}" })
s = +"text"
def s.length = 99
200.times { x = [1]; x.extend(Loud); y = +"q"; def y.size = 1; y.size }
churn
puts arr.sum, h[:a], s.length, [1, 2].sum, ({ a: 1 }[:a]), "abc".length

# the entries of a module: an include into it after the objects are gone
churn
module Loud
  include(Module.new { def extra = "extra #{text}" })
end
puts z.extra, Note.new("n").extend(Loud).extra

# ivars of an exception
class Oops < StandardError
  def initialize(info)
    @info = info
    super("oops")
  end
  attr_reader :info
end
errs = 0
300.times do |i|
  raise Oops.new("info #{i}" * 10)
rescue Oops => err
  errs += 1 if err.info == "info #{i}" * 10
end
kept = begin
  raise Oops, "kept"
rescue Oops => err
  err
end
kept.instance_variable_set(:@more, [1, 2])
churn
300.times { |i| begin; raise Oops, i; rescue Oops; end }
puts errs, kept.info, kept.instance_variable_get(:@more).inspect, kept.instance_variables.inspect

# the locations of an exception raised in a singleton method
def raised
  o = Note.new("r")
  def o.boom = raise("boom")
  o.boom
rescue => e
  e
end
r = raised
churn
puts r.backtrace_locations.first.base_label, r.backtrace.size == r.backtrace_locations.size

# class level ivars, also of a class made at run time
class Holder
  @list = [1]
  class << self
    attr_accessor :list
  end
end
Holder.list << 2
ks = Array.new(20) { |i| Class.new { @n = i; singleton_class.attr_reader :n } }
churn
puts Holder.list.inspect, ks.sum(&:n)

# in threads
puts Array.new(4) { |t| Thread.new { churn(100); t } }.map(&:value).inspect
