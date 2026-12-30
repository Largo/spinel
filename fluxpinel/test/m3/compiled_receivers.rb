# A call of compiled code keeps the kind of its receiver. A String literal, a
# String, an instance of a subclass, one with a singleton class: each is a kind.
class Object; def safe? = false; end
class Safe < String
  def safe? = @no.nil?
  def to_s = self
  def unsafe! = @no = true
end
class List < Array; def size = "own"; end
class Map < Hash; def [](k) = "own #{k}"; end

def safe(v) = v.safe?
def size(v) = v.size
def at(v, k) = v[k]
def empty(v) = v.empty?
def nothing(v) = v.nil?
def not(v) = !v
def kind(v) = v.class
def string?(v) = v.is_a?(String)
def number?(v) = Integer === v
def which(v)
  case v
  when Safe then :safe
  when String then :string
  when Integer, Float then :number
  when nil then :nil
  when :a, :b then :ab
  when List then :list
  when Array then :array
  when Module then :module
  else :other
  end
end

strings = [Safe.new("a"), "b", String.new("c"), "d".dup, :e, 6, 7.0, nil, true, false, List[1, 2], [3], Map.new, { 1 => 2 }, Safe, Kernel, 1..2]
[50, 3].each do |n|
  strings.rotate(n).each do |v|
    r = nil
    n.times { r = [safe(v), nothing(v), not(v), string?(v), number?(v), which(v)] }
    p [v.to_a, r, kind(v)] if v.is_a?(Hash)
    p [v, r, kind(v)] unless v.is_a?(Hash)
  end
end
p strings.map { |v| [safe(v), nothing(v), not(v), string?(v), number?(v), which(v), kind(v)] }.hash == strings.map { |v| [safe(v), nothing(v), not(v), string?(v), number?(v), which(v), kind(v)] }.hash

sized = ["abc", List[1, 2, 3], [1, 2], { a: 1 }, Safe.new("four"), Map.new]
60.times { |i| size(sized[i % sized.size]) }
p sized.map { |v| size(v) }, sized.map { |v| empty(v) }
40.times { at([1, 2], 1) }
p at([1, 2], 1), at({ 1 => :one }, 1), at("xyz", 1), at(Map.new, 1), at(->(x) { x + 1 }, 1), at([1, 2], -1), at([1, 2], 5), at([1, 2], 0..0)

# a singleton class made after the call was compiled
s = Safe.new("s")
t = "t".dup
u = Object.new
40.times { nothing(s); nothing(t); nothing(u); safe(s); safe(t); safe(u); empty(s); empty(t) }
def s.nil? = :s
def t.nil? = :t
def u.nil? = :u
def t.safe? = :t
def t.empty? = :t
p [s, t, u].map { |v| nothing(v) }, [s, t, u].map { |v| safe(v) }, [empty(s), empty(t)]
p nothing(Safe.new("x")), nothing("y"), nothing(Object.new), safe("z"), empty("")
a = [1]
40.times { at(a, 0); size(a) }
def a.[](i) = "a#{i}"
def a.size = "size"
p at(a, 0), size(a), at([5], 0), size([5])

# a method of the program for a builtin class, after the call
class Integer; def nil? = :int; end
class NilClass; def ! = :never; end
class Symbol; def is_a?(k) = "#{k}?"; end
class Array; def empty? = :who_knows; end
p nothing(1), nothing(nil), not(nil), not(1), string?(:a), string?("a"), empty([]), empty({})
class Integer; undef_method :nil?; end
p((nothing(1) rescue $!.class), nothing(1.5))
