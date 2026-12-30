# The singleton class of an object goes with the object, but what comes from it can stay: a clone has its methods, a def
# in the body of `class << o` can be one of another class, and a Method or an exception can name an alias of it. (The
# objects that are made after a collection get the memory of what went.)
class C
  Z = :outer
  def foo(x) = [:foo, x]
  def fails(x) = raise("fails #{x}")
end
class Other
  Z = :other
end

def junk
  2.times { GC.start }
  300.times do |i|
    x = Other.new
    class << x
      Z = :junk
      def zork(a, b, c) = [Z, a, b, c]
      attr_writer :m1, :m2
      alias q2 m1=
      private :m2=
    end
    x.zork(1, 2, 3)
  end
end

# a clone of an object with a singleton class, and a clone of the clone
def source
  o = C.new
  class << o
    LIMIT = 55
    def limit = LIMIT
    def outer = [Z, String, self.class]
    def twice(n = LIMIT) = n * 2
    alias again limit
    @@seen = 0 if false
    private def hidden = LIMIT + 1
    def shown = hidden
  end
  o
end
clones = 40.times.map { source.clone }
deep = 40.times.map { source.clone.clone }
frozen = 40.times.map { source.clone(freeze: true) }
strings = 40.times.map { s = +"text"; class << s; MARK = "!"; def marked = self + MARK; end; s.clone }
junk
p clones.map { |c| [c.limit, c.outer, c.twice, c.again, c.shown] }.tally, deep.map { |c| [c.limit, c.outer, c.again] }.tally
p frozen.map { |c| [c.limit, c.frozen?] }.tally, strings.map(&:marked).tally
more = clones.map(&:clone)
clones.clear
junk
p more.map(&:limit).tally, more.map { |c| c.singleton_class.instance_method(:limit) }.map { |m| m.bind_call(more[0]) rescue $!.class }.tally.size

# the clone has the constants too, as its own
o = source
class << o
  class Inner; def limit = LIMIT; end
  autoload :Later, "./never_loaded"
  def inner = Inner.new.limit
  def nesting = Module.nesting
  def make = (def made = LIMIT; made)
end
c = o.clone
k, l = o.singleton_class, c.singleton_class
p l.constants(false).sort, l.const_get(:LIMIT), l.autoload?(:Later), c.nesting == [l], o.nesting == [k], c.make, c.inner
p l.const_source_location(:LIMIT) == k.const_source_location(:LIMIT), (o.made rescue $!.class)
k.send(:remove_const, :LIMIT)
k.const_set(:LIMIT, 6)
p o.limit, c.limit, c.again, c.clone.limit, o.clone.limit, l.instance_method(:limit).bind_call(c)
p %i[limit again].map { |m| [c.method(m).owner == l, o.method(m).owner == k] }
o = k = nil
junk
p c.limit, c.again, c.make, c.nesting == [l], l.const_get(:LIMIT)

# a def of another class or object in the body
class Holder; end
def give(target, kind)
  o = Object.new
  $target = target
  $kind = kind
  class << o
    X = 7
    attr_reader :w
    private
    case $kind
    when 0 then def $target.value = X
    when 1 then $target.class_eval { def value = X }
    when 2 then $target.extend(Module.new { def value = X })
    when 3 then $target.instance_eval { def value = X }
    when 4 then $target.define_singleton_method(:value) { X }
    when 5 then $target.const_set(:S, Struct.new(:a) { def value = [X, a] })
    when 6 then $target.singleton_class.define_method(:value, Module.new { def value = X }.instance_method(:value))
    end
  end
end
objects = [0, 2, 3, 4, 6].to_h { |k| [k, 30.times.map { Holder.new.tap { |t| give(t, k) } }] }
classes = 30.times.map { Class.new.tap { |t| give(t, 1) } }
structs = 30.times.map { Class.new.tap { |t| give(t, 5) } }
junk
p objects.transform_values { |l| l.map(&:value).tally }, classes.map { |k| k.new.value }.tally, structs.map { |k| k::S.new(1).value }.tally
again = objects[0].map(&:clone)
objects = nil
junk
p again.map(&:value).tally

# a Method of an alias, or of a copy with another visibility, and the frames of an exception
def aliased(kind)
  o = C.new
  case kind
  when 0 then o.singleton_class.alias_method :bar, :foo
  when 1 then class << o; alias bar foo; end
  when 2 then class << o; private :foo; end
  end
  o.method(kind == 2 ? :foo : :bar).unbind
end
unbound = 3.times.map { |k| 30.times.map { aliased(k) } }
errors = 30.times.map do |i|
  o = C.new
  o.singleton_class.alias_method :bar, :fails
  begin; o.bar(i); rescue => e; e; end
end
junk
unbound.each { |l| p l.map { |m| [m.name, m.original_name, m.arity, m.source_location[1]] }.tally }
p errors.map { |e| [e.backtrace_locations.first.label[/\w+\z/] == e.backtrace.first[/(\w+)'\z/, 1], e.backtrace_locations.first.lineno] }.tally

# and what nothing has goes
$gone = Hash.new(0)
def count(name) = ObjectSpace.define_finalizer(yield, FIN[name])
FIN = Hash.new { |h, k| h[k] = proc { $gone[k] += 1 } }
def garbage
  60.times do
    a = source
    b = a.clone
    count(:source) { a }
    count(:clone) { b }
    b.limit
    c = Holder.new
    give(c, 0)
    count(:holder) { c }
  end
end
garbage
4.times { junk }
p %i[source clone holder].map { |k| $gone[k] > 30 }
