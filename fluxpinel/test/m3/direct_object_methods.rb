# The builtin methods of Object on an object of the program, which a call node
# runs directly once it knows the class: the answers, and every change after
# which the call has to go to a method of the program, or to an error.

class Plain
  attr_accessor :a
  def initialize(a = 1) = @a = a
  def one = 1
  def self_calls
    [frozen?, nil?, instance_variable_get(:@a), instance_variable_defined?(:@zz), tap { |x| x }.equal?(self),
     self.then { |x| x.one }, is_a?(Plain), respond_to?(:one), self.class, itself.equal?(self), object_id == self.object_id,
     send(:one), method(:one).call, instance_exec(4) { |n| n + @a.to_i }, self == self, dup.class, hash == self.hash]
  end
  private def hidden = :hidden
  protected def shielded = :shielded
end

# Each line is one call node, which the calls below make warm.
def calls(o, other)
  r = []
  r << o.frozen? << o.nil? << o.itself.equal?(o) << o.class
  r << (o.object_id == o.__id__) << (o.hash == o.hash) << o.object_id.class
  r << (o == other) << (o != other) << o.equal?(other) << o.eql?(other) << (o === other) << (o <=> other)
  r << (o == o) << (o != o) << o.equal?(o) << o.eql?(o) << (o === o) << (o <=> o)
  r << o.instance_variable_get(:@a) << o.instance_variable_get("@a") << o.instance_variable_get(:@none)
  r << o.instance_variable_defined?(:@a) << o.instance_variable_defined?(:@none) << o.instance_variables
  r << o.tap { |x| x.equal?(o) }.equal?(o) << o.then { |x| x.class } << o.yield_self { 5 }
  r << o.is_a?(Plain) << o.kind_of?(Comparable) << o.instance_of?(Object)
  r << o.respond_to?(:one) << o.respond_to?(:hidden) << o.respond_to?(:hidden, true) << o.respond_to?("nope")
  r << o.send(:one) << o.public_send(:one) << o.__send__(:frozen?) << o.send("one")
  r << o.method(:one).call << o.instance_exec(2) { |n| [self.class, n] } << o.instance_eval { @a }
  r << o.dup.class << o.clone.class << !o
  r
end

a, b = Plain.new, Plain.new
3.times { calls(a, b) }
p calls(a, b)
3.times { a.self_calls }
p a.self_calls

puts "-- ivars"
def ivset(o, n, v) = o.instance_variable_set(n, v)
o = Plain.new
3.times { |i| ivset(o, :@a, i) }
p ivset(o, :@b, 5), ivset(o, "@c", 6), o.instance_variables, o.a
o.remove_instance_variable(:@b)
p o.instance_variables, o.instance_variable_get(:@b), o.instance_variable_defined?(:@b)
ivset(o, :@b, 7)
p o.instance_variables
def ivget(o, n) = o.instance_variable_get(n)
[:a, "a", :"@1", "@", :@@a, "@a b", 3, nil].each do |n|
  begin
    p ivget(o, n)
  rescue NameError, TypeError => e
    puts "#{e.class}: #{e.message}"
  end
  begin
    p ivset(o, n, 1)
  rescue NameError, TypeError => e
    puts "#{e.class}: #{e.message}"
  end
end
o.freeze
p o.frozen?
begin
  ivset(o, :@a, 1)
rescue FrozenError => e
  puts e.message.sub(/0x\h+/, "0x"), e.receiver.equal?(o)
end
p o.dup.frozen?, o.clone.frozen?, o.clone(freeze: false).frozen?, Plain.new.clone(freeze: true).frozen?
begin
  o.clone(freeze: 1)
rescue ArgumentError => e
  puts e.message
end

puts "-- arguments"
def try
  yield
rescue ArgumentError, NoMethodError, NameError, TypeError, LocalJumpError => e
  puts "#{e.class}: #{e.message.sub(/0x\h+/, "0x")}"
end
o = Plain.new
2.times do
  try { p o.frozen?(1) }
  try { p o.hash(1) }
  try { p o.itself(1) }
  try { p o.is_a? }
  try { p o.is_a?(1) }
  try { p o.instance_of?("x") }
  try { p o.instance_variable_get }
  try { p o.dup(1) }
  try { p o.method(:nope) }
  try { p o.public_method(:hidden) }
  try { p o.send }
  try { p o.send(:nope) }
  try { p o.public_send(:hidden) }
  try { p o.public_send(:shielded) }
  try { p o.hidden }
  try { p o.shielded }
  try { p o.tap }
  try { p o.raise("x") }
  try { p o.block_given? }
  try { p o.respond_to?(1) }
  try { p o.extend }
  try { p o.extend(3) }
end
p o.send(:hidden), o.__send__(:shielded)

puts "-- the block"
p o.then.class, (o.frozen? { 1 }), (o.dup { 1 }).class
def out_of(o) = o.tap { return 5 }
p out_of(o)
p o.tap { break 6 }, o.then { next 7 }
p [o].map(&:frozen?), [o].map(&:itself).first.equal?(o)

puts "-- a method of the program for each name"
NAMES = %i[frozen? nil? itself class object_id __id__ hash == != equal? eql? === <=> instance_variable_get
           instance_variable_defined? instance_variables tap then yield_self is_a? kind_of? instance_of? respond_to?
           public_send method instance_exec dup clone !]
class Changed < Plain; end
$VERBOSE = nil
def site(o, m, args)
  case m
  when :frozen? then o.frozen?
  when :nil? then o.nil?
  when :itself then o.itself
  when :class then o.class
  when :object_id then o.object_id
  when :__id__ then o.__id__
  when :hash then o.hash
  when :== then o == args[0]
  when :!= then o != args[0]
  when :equal? then o.equal?(args[0])
  when :eql? then o.eql?(args[0])
  when :=== then o === args[0]
  when :<=> then o <=> args[0]
  when :instance_variable_get then o.instance_variable_get(:@a)
  when :instance_variable_defined? then o.instance_variable_defined?(:@a)
  when :instance_variables then o.instance_variables
  when :tap then o.tap { 1 }
  when :then then o.then { 1 }
  when :yield_self then o.yield_self { 1 }
  when :is_a? then o.is_a?(Plain)
  when :kind_of? then o.kind_of?(Plain)
  when :instance_of? then o.instance_of?(Plain)
  when :respond_to? then o.respond_to?(:one)
  when :public_send then o.public_send(:one)
  when :method then o.method(:one)
  when :instance_exec then o.instance_exec { 1 }
  when :dup then o.dup
  when :clone then o.clone
  when :! then !o
  end
end
NAMES.each do |m|
  o = Changed.new
  3.times { site(o, m, [o]) }
  Changed.define_method(m) { |*| :mine }
  x = site(o, m, [o])
  y = m == :public_send ? :mine : o.public_send(m, *(m.inspect =~ /[a-z]\?|=|_get/ && ![:frozen?, :nil?].include?(m) ? [o] : []))
  Changed.send(:remove_method, m)
  z = site(o, m, [o])
  p [m, x, y, z == :mine]
end

puts "-- a singleton method, a module and an undef"
o, q = Plain.new, Plain.new
def look(o) = [o.frozen?, o.hash == 1, (o.instance_variable_get(:@a) rescue $!.class)]
3.times { look(o) }
def o.frozen? = :own
p look(o), look(q)
module Loud; def hash = 1; end
q.extend(Loud)
p look(q), look(o)
class Plain; prepend(Module.new { def frozen? = :prepended }); end
p look(o), look(q), look(Plain.new)
class Under < Plain; undef_method :instance_variable_get; end
u = Under.new
p look(u), look(Plain.new)
module Late; def frozen? = :late; end
class Free; def go = frozen?; end
class Object; def itself = :all; end
p Free.new.itself, Plain.new.itself
class Object; remove_method :itself; end
f = Free.new
2.times { f.go }
class Free; include Late; end
p f.go, f.frozen?
module Kernel; def frozen? = :kernel; end
class Bare; end
p Bare.new.frozen?

puts "-- == by the program"
class Eq
  attr_reader :v
  def initialize(v) = @v = v
  def ==(o) = o.is_a?(Eq) && v == o.v
end
e1, e2, e3 = Eq.new(1), Eq.new(1), Eq.new(2)
2.times do
  p [e1 == e2, e1 != e2, e1 === e2, e1 <=> e2, e1.eql?(e2), e1.equal?(e2), e1 != e3, e1 === e3, e1 <=> e3]
end

puts "-- the hooks of dup"
class Copy
  attr_accessor :log, :kid
  def initialize = @log = []
  def initialize_copy(o) = (@log = o.log + [:copy]; super)
end
c = Copy.new
def c.only = :only
2.times { p c.dup.log, c.clone.log, c.clone.only, c.dup.respond_to?(:only) }
class Copy; def initialize_dup(o) = (super; @log += [:dup]); end
class Copy; def initialize_clone(o, freeze: nil) = (super; @log += [:clone, freeze]); end
p c.dup.log, c.clone.log, c.clone(freeze: true).log

puts "-- respond_to? and its hook"
class Hook
  def respond_to_missing?(n, all) = n.to_s.start_with?("x") ? (all ? :all : :some) : super
  def method_missing(n, *a) = n.to_s.start_with?("x") ? [n, a] : super
end
h = Hook.new
def knows(o, n) = o.respond_to?(n)
3.times { p [knows(h, :xa), knows(h, :ya), h.respond_to?(:xb, true), h.xa(1), h.send(:xb, 2), h.method(:xc).call(3)] }
try { h.ya }
class Hook; def respond_to_missing?(n, all) = n == :ya; end
p [knows(h, :xa), knows(h, :ya)]

puts "-- others with the methods of Object"
class Num < Numeric; end
class Basic < BasicObject; def go = !self; end
p Num.new.frozen?, Num.new.integer?, Basic.new.go
try { Basic.new.frozen? }
p main = self.to_s, frozen?, self.class, inspect
S = Struct.new(:hash, :x)
p S.new(1, 2).hash, S.new(1, 2).x, S.new(1, 2).frozen?
p ENV.to_s, ENV.class, ENV.frozen?

# the NameError of a method that public_method does not give keeps the name and the class
hid = Class.new { private def away = 1 }.new
[:away, "away", :nope].each do |n|
  hid.public_method(n)
rescue NameError => e
  p e.name, e.receiver.equal?(hid.class)
end

# a BasicObject.new
none = BasicObject.new
nun = BasicObject.new
3.times { p none.equal?(none), none.equal?(nun), none.equal?(1), none == none, none == nun, none != nun, !none }
def none.==(o) = :single
p none == nun, nun == none, none.equal?(none)
class BasicObject; def ==(o) = :reopened; end
p nun == nun, nun.equal?(nun)
class BasicObject; def equal?(o) = :again; end
p nun.equal?(nun)
