# spinel: gc-stress
# Array#replace with the array itself leaves the array as it is. A general
# Array held in a boxed slot went through the boxed replace, which emptied
# the receiver before it read the source: the source was the receiver, so
# nothing was left to copy and the array lost every element. A typed array
# has the guard, but took it ahead of the frozen check, so a frozen array
# replaced with itself did not raise.

class Item
  attr_reader :n
  def initialize(n); @n = n; end
  def inspect; "#<Item #{@n}>"; end
end

def show(label, a)
  puts "#{label}: #{a.inspect} #{a.size}"
end

# the array becomes a general one in a boxed local: push(nil), then -=
def grown
  a = Array.new(1) { 9 }
  a.push(821, nil)
  a -= [10]
  a.replace(a)
  p a
end
grown

# a boxed local of each element kind
def boxed(kind)
  case kind
  when :int then [1, 2, 3]
  when :int_nil then [1, nil, 3]
  when :float then [1.5, 2.5, 3.5]
  when :str then ["a", "b", "c"]
  when :sym then [:a, :b, :c]
  when :mixed then [1, "a", nil, :s, 2.5]
  when :obj then [Item.new(1), Item.new(2)]
  when :nested then [[1, 2], [3]]
  when :empty then []
  else "no array"
  end
end

kinds = [:int, :int_nil, :float, :str, :sym, :mixed, :obj, :nested, :empty]

kinds.each do |k|
  a = boxed(k)
  a.replace(a)
  show("#{k} replace", a)
end

# the value of the call is the receiver
kinds.each do |k|
  a = boxed(k)
  b = a.replace(a)
  puts "#{k} value: #{b.inspect} #{b.equal?(a)}"
  p a.replace(a).size
end

# after a shift (a start offset), and around a push
kinds.each do |k|
  a = boxed(k)
  next if a.empty?
  a.shift
  a.replace(a)
  show("#{k} shifted", a)
  a.push(a[0])
  a.replace(a)
  show("#{k} pushed", a)
  a.replace(a)
  a.push(a[-1])
  show("#{k} then push", a)
  a.unshift(a[0])
  a.replace(a)
  show("#{k} unshifted", a)
end

# an instance variable, an attr_accessor, a global and a captured local
class Holder
  attr_accessor :list
  def initialize(list)
    @list = list
    @own = list.dup
  end
  def replace_own
    @own.replace(@own)
    @own
  end
  def push_then_replace(v)
    @own.push(v)
    @own.replace(@own)
  end
end

kinds.each do |k|
  h = Holder.new(boxed(k))
  show("#{k} ivar", h.replace_own)
  show("#{k} ivar push", h.push_then_replace(nil))
  h.list.replace(h.list)
  show("#{k} attr", h.list)
  h.list = h.list.replace(h.list)
  show("#{k} attr set", h.list)
end

$held = boxed(:mixed)
$held.replace($held)
show("global", $held)
$held.push(:more)
p $held.replace($held)

cap = boxed(:int_nil)
again = -> { cap.replace(cap) }
show("capture", again.call)
cap.push("x")
[1, 2].each { cap.replace(cap) }
show("capture in block", cap)

# arrays of one kind in typed locals keep their elements too
ti = [1, 2, 3]
ti.replace(ti)
p ti
tn = [1, nil, 3]
tn.replace(tn)
p tn
tf = [1.5, 2.5]
tf.replace(tf)
p tf
ts = ["a", "b"]
ts.replace(ts)
p ts
ty = [:a, :b]
ty.replace(ty)
p ty
tm = [1, "a", nil]
tm.replace(tm)
p tm
to = [Item.new(1), Item.new(2)]
to.replace(to)
p to
tsh = [0, 1, 2]
tsh.shift
tsh.replace(tsh)
p tsh

# a frozen array replaced with itself raises, as with any other source
def frozen_self(label, a)
  a.freeze
  a.replace(a)
  puts "#{label}: no error"
rescue FrozenError => e
  puts "#{label}: #{e.message}"
end

frozen_self("frozen int", [1, 2, 3])
frozen_self("frozen int nil", [1, nil, 3])
frozen_self("frozen float", [1.5, 2.5])
frozen_self("frozen str", ["a", "b"])
frozen_self("frozen sym", [:a, :b])
frozen_self("frozen mixed", [1, "a", nil])
frozen_self("frozen obj", [Item.new(1)])
kinds.each { |k| frozen_self("frozen boxed #{k}", boxed(k)) }

fi = [1, 2, 3].freeze
begin
  fi.replace(fi)
rescue FrozenError => e
  puts e.message
end
ff = [1.5, 2.5].freeze
begin
  ff.replace(ff)
rescue FrozenError => e
  puts e.message
end
fs = ["a", "b"].freeze
begin
  fs.replace(fs)
rescue FrozenError => e
  puts e.message
end
p fi, ff, fs

# the other calls that read the array while they change it
kinds.each do |k|
  a = boxed(k)
  a.concat(a)
  show("#{k} concat", a)
  a = boxed(k)
  a.push(*a)
  show("#{k} push", a)
  a = boxed(k)
  a.unshift(*a)
  show("#{k} unshift", a)
  a = boxed(k)
  a.insert(1, *a)
  show("#{k} insert", a)
  a = boxed(k)
  a[1, 0] = a
  show("#{k} splice", a)
  a = boxed(k)
  a.fill(a[0])
  show("#{k} fill", a)
  a = boxed(k)
  p a.zip(a)
  p a.product(a).size
  p a - a
  p a & a
  p a | a
  p a + a
end
