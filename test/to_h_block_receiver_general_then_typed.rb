# spinel: gc-stress
# to_h with a block on a receiver that is general for a while and typed in
# the end. Two differently typed containers met in the variable (a swap, a
# Hash rebuilt from its pairs), a later store widens the narrower one, and
# both settle to one typed Array or Hash; or the call stands in a method
# that is copied per argument type.

# Locals swapped by a multiple assignment.
a = [-2, 1, 7.75, nil, "a b"]
b = [9]
a, b = b, a
p(b.push(:c))
p(a.to_h { |x| [x, 1] })
p(b.to_h { |x| [x.inspect, x] })
p(b.to_h { [_1, _1.class] })
p(b.to_h { [it.to_s, it] })
p(b.to_h do |x| [x.class, x] end)
p(a.to_h { |x, y| [x, y] })
p(a.to_h { |x| [x, 1] }.keys)
p(a&.to_h { |x| [x, 2] })

# The value is not read.
a.to_h { |x| puts "seen #{x.inspect}"; [x, 1] }
b.to_h { |x| puts "seen #{x.inspect}"; [x, 1] }

# The block leaves early, counts, or raises.
p(b.to_h { |x| next [0, 0] if x.nil?; [x, 1] })
p(b.to_h { |x| break 7 if x.nil?; [x, 1] })
n = 0
p(b.to_h { |x| n += 1; [n, x] })
p n
begin
  b.to_h { |x| raise "stop at #{x.inspect}" if x == 7.75; [x, 1] }
rescue => e
  puts e.message
end
begin
  b.to_h { |x| x }
rescue TypeError => e
  puts e.message
end
begin
  a.to_h { |x| [x, 1, 2] }
rescue ArgumentError => e
  puts e.message
end

# Other element types: Symbol and Integer, String, Float, nil.
syms = [:s]
ints = [1]
syms, ints = ints, syms
syms.push(:t)
p syms, ints
p(syms.to_h { |x| [x, 1] })
p(ints.to_h { |x| [x.to_s, x] })

strs = ["s"]
none = []
strs, none = none, strs
strs.push("t")
p(strs.to_h { |x| [x, x.size] })
p(none.to_h { |x| [x.upcase, x] })

flts = [1.5]
nums = [9]
flts, nums = nums, flts
nums.push(2.5)
flts.push(0.5)
p(flts.to_h { |x| [x, 1] })
p(nums.to_h { |x| [x.to_s, x] })

nils = [nil, 3]
some = [1, 2]
nils, some = some, nils
p(nils.to_h { |x| [x, 1] })
p(some.to_h { |x| [x.to_s, x] })

# Arrays of pairs.
pairs = [[1, 2], ["k", :v]]
ipairs = [[3, 4]]
pairs, ipairs = ipairs, pairs
ipairs.push([nil, 5.5])
p(pairs.to_h { |k, v| [v, k] })
p(ipairs.to_h { |(k, v)| [v, k] })
p(ipairs.to_h { |pair| pair.reverse })

# Hashes.
h = {1 => "x"}
g = {2 => 3}
h, g = g, h
h[:c] = 1
p h, g
p(h.to_h { |k, v| [k, v] })
p(g.to_h { |k, v| [v, k] })
p(h.to_h { |k| [k, 1] })
p(g.to_h { [_2, _1] })
p(h.to_h { |k, v| [k.to_s, v] }.keys)
p(h&.to_h { |k, v| [v, k] })
h.to_h { |k, v| puts "#{k.inspect} #{v.inspect}"; [k, v] }
p(g.to_h { |k, v| next [0, 0] if v == "x"; [k, v] })
p(h.to_h { |k, v| break k if v == 1; [k, v] })
p(g.to_h { |*kv| [kv, 1] })
begin
  h.to_h { |k, v| k }
rescue TypeError => e
  puts e.message
end
begin
  h.to_h { |k, v| [k] }
rescue ArgumentError => e
  puts e.message
end

sh = {"a" => 1}
sg = {"b" => "c"}
sh, sg = sg, sh
sg["z"] = :s
p(sh.to_h { |k, v| [k, v] })
p(sg.to_h { |k, v| [v, k] })

# A Hash rebuilt from its pairs in the same variable, then merged into.
def rebuilt_and_merged
  a = {k13: "x", k2: "bc"}
  b = {}
  a = Hash[a.to_a]
  p(a.merge!(b))
  p(a.to_h { |k, v| [v, k] })
end
rebuilt_and_merged
ra = {1 => 2}
rb = {"x" => :y}
ra = Hash[ra.to_a]
ra.merge!(rb)
p(ra.to_h { |k, v| [v, k] })
p(ra.to_h { |k| [k, 0] })

# A local that is nil or the Array, and values made from the Arrays.
u = [1, "x"]
v = [3, 4]
u, v = v, u
u.push(:c)
maybe = nil
maybe = u if ARGV.empty?
p(maybe&.to_h { |x| [x, 1] })
p(maybe.to_h { |x| [x, 2] })
never = nil
never = v unless ARGV.empty?
p(never&.to_h { |x| [x, 1] })
p(never.to_h { |x| [x, 1] })
either = ARGV.empty? ? u : v
p(either.to_h { |x| [x, 3] })
both = [u, v]
p(both.map { |arr| arr.to_h { |x| [x, 4] } })
p(both[1].to_h { |x| [x, 5] })
p((ARGV.empty? ? v : u).to_h { |x| [x.to_s, 6] })
p(u.dup.to_h { |x| [x, 7] })
p((u + v).to_h { |x| [x, 8] })

# Captured by a lambda and by blocks.
show = lambda { u.to_h { |x| [x, 1] } }
p show.call
[1].each { p(v.to_h { |x| [x.to_s, x] }) }
2.times { |i| p(u.to_h { |x| [x, i] }) }

# In a method: its own locals, a return from the block, a yield in it.
def swapped_locals
  a = [1, "x"]
  b = [3, 4]
  a, b = b, a
  a.push(:c)
  [a.to_h { |x| [x, 1] }, b.to_h { |x| [x.to_s, x] }]
end
p swapped_locals

def returns_from_block
  a = [1, "x"]
  b = [3, 4]
  a, b = b, a
  a.push(:c)
  a.to_h { |x| return 9 if x == 4; [x, 1] }
end
p returns_from_block

def yields_in_block
  a = [1, "x"]
  b = [3, 4]
  a, b = b, a
  a.push(:c)
  a.to_h { |x| [x, yield(x)] }
end
p(yields_in_block { |x| x.to_s })

# Parameters and a method's value.
def swap_params(a, b)
  a, b = b, a
  a.push(:c)
  [a.to_h { |x| [x, 1] }, b.to_h { |x| [x.to_s, x] }]
end
p swap_params([1, "x"], [3, 4])

def table_of(a)
  a.to_h { |x| [x, 1] }
end
p table_of(u), table_of(v)

def pick(n)
  a = [1, "x"]
  b = [3, 4]
  a, b = b, a
  a.push(:c)
  n > 0 ? a : b
end
p(pick(1).to_h { |x| [x, 1] })
p(pick(0).to_h { |x| [x, 1] })

# Instance variables and accessors.
class Shelf
  attr_accessor :items, :other
  def initialize
    @items = [1, "x"]
    @other = [3, 4]
  end
  def swap
    t = @items
    @items = @other
    @other = t
    @items.push(:c)
    self
  end
  def table = @items.to_h { |e| [e, 1] }
  def by_reader = items.to_h { |e| [e.to_s, e] }
  def other_table = @other.to_h { |e| [e, 2] }
  def by_self = self.other.to_h { |e| [e, 3] }
end
shelf = Shelf.new.swap
p shelf.table, shelf.by_reader, shelf.other_table, shelf.by_self
p(shelf.items.to_h { |e| [e, 4] })
p(shelf.other.to_h { |e| [e, 5] })

crate = Shelf.new
crate.items, crate.other = crate.other, crate.items
crate.items.push(:d)
p(crate.items.to_h { |e| [e, 6] })
p(crate.other.to_h { |e| [e, 7] })

Pair = Struct.new(:left, :right)
pr = Pair.new([1, "x"], [3, 4])
pr.left, pr.right = pr.right, pr.left
pr.left.push(:e)
p(pr.left.to_h { |e| [e, 8] })
p(pr.right.to_h { |e| [e, 9] })

# Globals.
$ga = [1, "x"]
$gb = [3, 4]
$ga, $gb = $gb, $ga
$ga.push(:c)
p($ga.to_h { |x| [x, 1] })
p($gb.to_h { |x| [x.to_s, x] })
def from_global = $ga.to_h { |x| [x, 2] }
p from_global

# A method copied per argument type: the parameter is general where the call
# is renamed, and typed in each copy.
def table_by_kind(x)
  puts "an Array" if x.is_a?(Array)
  x.to_h { |e| [e, 1] }
end
p table_by_kind([1, 2])
p table_by_kind({a: 1})
p table_by_kind(["s"])
p table_by_kind([1.5])
p table_by_kind([:s, 1])
p table_by_kind(1..3)
p table_by_kind(nil)

def table_or_error(x)
  puts "an Integer" if x.is_a?(Integer)
  x.to_h { |e| [e, 1] }
rescue NoMethodError => e
  e.message
end
p table_or_error([1, 2])
p table_or_error({a: 1})
p table_or_error(3)
p table_or_error("str")
p table_or_error(:sym)
p table_or_error(1.5)
