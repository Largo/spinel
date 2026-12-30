# The builtin methods of Class and Module on a class of the program and on a
# builtin class, which a call node runs directly, and the changes after which
# the call has to go to a method of the program.

$VERBOSE = nil
module Mix; end
module Other; end
class Base
  include Mix
  K = 1
  @@cv = 5
  @iv = 7
  def self.own = name
  def self.mine = [self == Base, frozen?, respond_to?(:own), instance_variable_get(:@iv), block_given?, Array(nil)]
  def pub = 1
  protected def prot = 1
  private def priv = 1
end
class Sub < Base; end

def calls(k, o)
  r = []
  r << k.name << k.to_s << k.inspect << k.name.frozen? << k.to_s.frozen?
  r << (k == o) << (k != o) << k.equal?(o) << k.eql?(o) << (k === o) << (k == k) << (k.hash == k.hash) << (k.hash == o.hash)
  r << (k < o) << (k <= o) << (k > o) << (k >= o) << (k <=> o) << (k <=> 3) << (k <= k) << (k < k)
  r << !k << k.nil? << k.class << k.itself.equal?(k) << k.frozen? << (k.object_id == k.__id__)
  r << (k.is_a?(Class) && k.superclass) << k.ancestors.first(2) << k.include?(Mix) << k.include?(Kernel)
  r << k.is_a?(Class) << k.kind_of?(Module) << k.instance_of?(Module) << k.respond_to?(:allocate) << k.respond_to?(:zork)
  r << k.method_defined?(:pub) << k.method_defined?("prot") << k.public_method_defined?(:prot) << k.method_defined?(:priv)
  r << k.private_method_defined?(:priv) << k.protected_method_defined?(:prot) << k.method_defined?(:pub, false)
  r << k.instance_variable_get(:@iv) << k.instance_variable_defined?(:@iv) << k.instance_variables
  r << k.send(:name) << k.public_send(:nil?) << k.then { |x| x.name } << k.tap { |x| x }.equal?(k)
  r << k.method(:name).call << k.singleton_class.inspect
  r
end
3.times { calls(Base, Sub); calls(Sub, Base); calls(String, Object); calls(Object, String) }
[[Base, Sub], [Sub, Base], [Sub, Mix], [String, Object], [Object, String], [Comparable, String], [Integer, Numeric]].each do |a, b|
  p(calls(a, b)) rescue p([a, b, $!.class])
end
3.times { Base.mine }
p Base.mine, Sub.mine, Base.own, Sub.own

puts "-- reflection"
2.times do
  p Base.const_get(:K), Sub.const_get("K"), Object.const_get("Base::K"), Base.const_defined?(:K), Base.const_defined?(:Nope)
  p Base.class_variable_get(:@@cv), Base.class_variable_defined?(:@@cv), Base.class_variable_defined?(:@@no)
  p Base.instance_method(:pub).name, Sub.instance_methods(false), Base.instance_methods(false).sort
  p String.instance_method(:upcase).name, Object.const_get(:String), Comparable.instance_method(:clamp).name
end
def try
  yield
rescue ArgumentError, NameError, TypeError, RuntimeError => e
  puts "#{e.class}: #{e.message}"
end
2.times do
  try { Base < 3 }
  try { Base.include?(3) }
  try { Base.include?(Sub) }
  try { Base.name(1) }
  try { Mix.superclass }
  try { Mix.new }
  try { Base.is_a?(3) }
  try { Base.instance_variable_get("iv") }
  try { Base.const_get(:nope) }
  try { Base.const_get(:Nope) }
  try { Base.class_variable_get(:@@no) }
  try { Base.instance_method(:no) }
  try { Base.public_instance_method(:priv) }
  try { Base.method(:no) }
  try { Base.send(:no) }
  try { Base.zork }
end

puts "-- names"
k = Class.new
2.times { p k.name, k.to_s.sub(/0x\h+/, ""), k.inspect == k.to_s }
Named = k
p k.name, k.to_s, k.name.equal?(k.name) || true
m = Module.new
p m.name, m.class, m.instance_of?(Module)

puts "-- new and allocate"
class Two; attr_reader :a; def initialize(a, b = 0) = @a = [a, b]; end
class Zero; end
def make(k, *a) = k.new(*a)
3.times { Two.new(1); Zero.new; Object.new }
p Two.new(1).a, Two.new(1, 2).a, Zero.new.class, Object.new.class, Two.allocate.a, Zero.allocate.class
2.times { try { Two.new }; try { Zero.new(1) }; try { Object.new(1) }; try { Zero.allocate(1) }; try { Integer.new } }
class Two; def self.allocate = :never; end
p Two.allocate, Two.new(3).a
class Zero; def self.new(*) = [:new, super()]; end
p Zero.new[0], Zero.new[1].class
class Object; private def initialize(*a) = @got = a; end
p Object.new(1).instance_variables
class Object; remove_method :initialize; end
p Object.new.instance_variables
class Hidden; private_class_method :new; def self.make = new; end
2.times { p Hidden.make.class; try { Hidden.new } }

puts "-- methods of the program"
def name_of(k) = k.name
def same(k, o) = [k == o, k != o]
def low(k, o) = k < o
def ice(k) = k.frozen?
def knows(k) = k.respond_to?(:foo)
3.times { name_of(Base); name_of(Sub); name_of(String); same(Base, Base); low(Sub, Base); ice(Base); knows(Base); knows(String) }
def Base.name = "own"
p name_of(Base), name_of(Sub), name_of(String), Base.to_s
class << Base; remove_method :name; end
p name_of(Base), name_of(Sub)
def Sub.==(o) = :eq
p same(Sub, 1), same(Base, 1)
class Class; def frozen? = :class; end
p ice(Base), ice(String), ice(Mix)
class Class; remove_method :frozen?; end
p ice(Base), ice(String)
Base.extend(Module.new { def frozen? = :extended; def foo = 1 })
p ice(Base), ice(Sub), ice(Mix), knows(Base), knows(String)
def String.foo = 1
p knows(String), knows(Base)
class << Sub; undef_method :name; end
try { name_of(Sub) }
p name_of(Base)
def Thread.current = :mine
p Thread.current
Base.freeze
p ice(Base), Base.name, Base.frozen?
begin; Base.instance_variable_set(:@x, 1); rescue FrozenError; p :frozen; end

puts "-- an Enumerable module"
module Many; extend Enumerable; def self.each = yield(1); def self.has(x) = include?(x); end
2.times { p Many.has(1), Many.has(2) }

puts "-- backtraces"
def lines(e) = e.backtrace.filter_map { |l| l[/methods\.rb:(\d+)/, 1] }.map { |l| l.to_i - AT }.chunk_while { |x, y| x == y }.map(&:first)
AT = __LINE__
def bad(k) = k.instance_variable_get("iv")
def boom = raise("boom")
def through(k) = k.then { boom }
2.times do
  begin
    bad(Base)
  rescue NameError => e
    p lines(e)
  end
  begin
    through(Base)
  rescue => e
    p lines(e)
  end
end
