# instance_variable_get, _set, _defined? and instance_variables with a name
# only the run gives, on a receiver of any kind, at several calls
class Base
  attr_reader :a
  def initialize(a)
    @a = a
  end
end
class Sub < Base
  attr_accessor :b, :flag
  def initialize(a, b)
    super(a)
    @b = b
    @flag = true
  end
end
class Empty; end
Rec = Struct.new(:m, :n) do
  def note = @note
  def note=(v)
    @note = v
  end
end
Val = Data.define(:q)
class Oops < StandardError
  attr_reader :code
  def initialize(msg = "oops", code = 1)
    super(msg)
    @code = code
  end
end
class List < Array
  attr_accessor :title
end
class Table < Hash
  attr_accessor :title
end
class Own
  def instance_variable_name = "@own"
  def method_missing(name, *args) = [:missing, name, args]
  def respond_to_missing?(*) = true
end
module Mod
  @level = 5
  class << self; attr_reader :level; end
end
class Counter
  @count = 1
  def self.count = @count
end

def try
  yield
rescue => e
  "#{e.class}: #{e.message.sub(/0x\h+/, 'XX')}"
end

def objects
  [Base.new(1), Sub.new(2, "two"), Empty.new, Rec.new(1, 2), Val.new(q: 1), Oops.new, List.new([1, 2]), Table.new,
   Own.new, Object.new, [1, 2], { a: 1 }, RuntimeError.new("r"), Comparable, Integer]
end
KLASSES = [Mod, Counter, Base, Rec]
names = ["@a", :@b, "@flag", :@code, "@title", :@note, "@m", :@new_name, "@level", :@count]

got = objects.map { |o| names.map { |n| try { o.instance_variable_get(n) } } }
got.each { |r| p r }
objects.each { |o| p names.map { |n| try { o.instance_variable_defined?(n) } } }
KLASSES.each { |o| p names.map { |n| [o.instance_variable_get(n), o.instance_variable_defined?(n)] } }
objects.each { |o| p try { o.instance_variables } }
objects.each do |o|
  puts "- #{o.is_a?(Module) ? o : o.class}"
  names.each do |n|
    r = try { o.instance_variable_set(n, [n, 1]) }
    next p(r) if r.is_a?(String)
    p [r, o.instance_variable_get(n), o.instance_variable_defined?(n)]
  end
  p o.instance_variables.sort
end

# a value of another kind than the class ever stores itself
s = objects[1]
["text", 2.5, nil, [1], 10**20, :sym].each do |v|
  %w[@a @b @flag].each { |n| s.instance_variable_set(n, v) }
  p [s.a, s.b, s.flag]
end
r = objects[3]
r.instance_variable_set("@note", 5)
p r.note, r.m, r.instance_variables, r
r.instance_variable_set("@m", :beside)
p r.m, r.instance_variable_get("@m"), r

# values with no variables of their own
[1, 2.5, nil, true, :sym, 10**20, (1..2), "lit"].each do |o|
  p names.first(2).map { |n| [o.instance_variable_get(n), o.instance_variable_defined?(n)] }
  p o.instance_variables, try { o.instance_variable_set(names[0], 1) }
end

# names that are no instance variable's, and values that are no name
bad = ["a", :b, "@", "@1", "@@x", "", "@a b", "@a-b", :"@é", "@A1_", nil, 1, [1]]
o = objects[0]
bad.each do |n|
  p [n, try { o.instance_variable_get(n) }, try { o.instance_variable_defined?(n) }, try { o.instance_variable_set(n, 1) }]
end
begin
  o.instance_variable_get(bad[1])
rescue NameError => e
  p e.name
end
class Named
  def to_str = "@a"
end
p o.instance_variable_get(Named.new)

# the receiver, the name and the value are evaluated in this order, once
def step(v, log) = (log << v.to_s[0, 5]; v)
log = []
step(o, log).instance_variable_set(step("@z", log), step(3, log))
p log.size, log[1..], o.instance_variables
log = []
p try { step([o].first, log).instance_variable_set(step("bad", log), step(4, log)) }, log.size

# frozen
objects.each do |x|
  next if x.is_a?(Module) || x.is_a?(Val)
  x.freeze
  p try { x.instance_variable_set(names[7], 1) }.sub(/: #<.*/, ""), x.instance_variable_defined?(names[7])
end
