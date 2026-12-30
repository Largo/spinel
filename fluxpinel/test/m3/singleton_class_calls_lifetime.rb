# A call on the singleton class of an object does not keep the object for good:
# a server that clones an object with an extended module on each request, as
# ActiveRecord does with a relation, would else grow with each one.

module Loud
  def shout = "#{text.upcase}!"
end

class Note
  attr_reader :text
  def initialize(text = "note") = @text = text
  def self.label = "label of #{superclass <= Note ? "a singleton class" : "Note"}"
  def self.define_method(name, ...) = super(:"#{name}_made", ...)
end

$freed = Hash.new(0)
FINALIZERS = Hash.new { |h, k| h[k] = proc { $freed[k] += 1 } }

COUNT = 60
def try(name)
  finalizer = FINALIZERS[name]
  COUNT.times do
    o = Note.new
    ObjectSpace.define_finalizer(o, finalizer)
    yield o
  end
  nil
end

CASES = {
  clone: ->(o) { o.extend(Loud); o.clone.shout },
  clone_with_def: ->(o) { def o.x = 1; o.clone.x },
  class_eval: ->(o) { o.singleton_class.class_eval { def q = 5 }; o.q },
  define_method: ->(o) { o.singleton_class.send(:define_method, :q) { 5 }; o.q_made },
  attr_accessor: ->(o) { o.singleton_class.attr_accessor(:q); o.q = 1 },
  include: ->(o) { o.singleton_class.include(Loud); o.shout },
  prepend: ->(o) { o.singleton_class.prepend(Loud); o.shout },
  reopen: ->(o) { class << o; def q = 1; attr_reader :w; end; o.q },
  constant: ->(o) { class << o; K = 1; def q = K; end; o.q },
  instance_methods: ->(o) { o.extend(Loud); o.singleton_class.instance_methods(false) },
  method_defined: ->(o) { o.extend(Loud); o.singleton_class.method_defined?(:shout) },
  ancestors: ->(o) { o.extend(Loud); o.singleton_class.ancestors.size },
  owner: ->(o) { def o.x = 1; o.method(:x).owner.inspect },
  ivar: ->(o) { o.singleton_class.instance_variable_set(:@a, o) },
  respond_to: ->(o) { o.extend(Loud); o.singleton_class.respond_to?(:foo) },
  alias_method: ->(o) { o.singleton_class.alias_method(:t2, :text); o.t2 },
  remove_method: ->(o) { def o.x = 1; o.singleton_class.send(:remove_method, :x) },
  undef_method: ->(o) { o.singleton_class.undef_method(:text) },
  compare: ->(o) { o.extend(Loud); o.singleton_class <= Note && o.singleton_class.is_a?(Class) },
  superclass: ->(o) { o.extend(Loud); o.singleton_class.superclass },
  class_method: ->(o) { o.singleton_class.label },
  method_value: ->(o) { o.singleton_class.method(:label).call },
}
CASES.each { |name, body| try(name, &body) }
# (the last ones can still be in a slot of the stack)
200.times { Note.new.extend(Loud).shout }
3.times { GC.start }
CASES.each_key { |name| puts "#{name}: #{$freed[name] >= COUNT / 2 ? "freed" : "kept"}" }

# the class methods that such a class answers are those of its superclass,
# until it gets its own
o = Note.new
k = o.singleton_class
puts Note.label, k.label
def Note.label = "again"
puts k.label, k.respond_to?(:label), k.respond_to?(:other)
def k.label = "own, then #{super}"
puts k.label, k.singleton_methods(false).inspect, Note.label
def Note.other = "other"
puts k.other, k.singleton_class.instance_methods(false).inspect
class << o
  class << self
    attr_accessor :deep
  end
  self.deep = 3
end
puts k.deep, k.singleton_class.method_defined?(:deep), Note.respond_to?(:deep)
class << Note
  undef_method :other
end
puts (k.other rescue $!.class)
