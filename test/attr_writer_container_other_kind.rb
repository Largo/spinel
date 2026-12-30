# An Array or Hash that only an attribute's writer stores in its ivar takes
# elements, keys and values of another kind, in the class and through the
# reader.
class Box
  attr_accessor :v
  def replaced = @v.replace(["x"])
end
class SubBox < Box; end

b = Box.new
b.v = [1, 2]
p b.replaced, b.v
s = SubBox.new
s.v = [1, 2]
p s.replaced, s.v
b.v = [1, 2].freeze
begin; b.replaced; rescue => e; p e.class; end
p b.v

class ReadBox; attr_accessor :v; end
o = ReadBox.new
o.v = [1, 2]
o.v.replace(["x", :y])
p o.v
o.v.replace([])
p o.v

class KeyBox
  attr_accessor :v
  def keys! = @v.transform_keys!(&:to_s)
end
k = KeyBox.new
k.v = {a: 1, b: 2}
p k.keys!, k.v

class KeyReadBox; attr_accessor :v; end
k = KeyReadBox.new
k.v = {a: 1}
k.v.transform_keys! { |x| x.to_s * 2 }
p k.v

class ValueBox
  attr_accessor :v
  def values! = @v.transform_values! { |x| x.to_s }
end
w = ValueBox.new
w.v = {1 => 1}
p w.values!, w.v

class LocalBox
  attr_accessor :v
  def add
    h = @v
    h["x"] = 1
    @v
  end
end
l = LocalBox.new
given = {a: 1}
l.v = given
p l.add, given
l = LocalBox.new
l.v = {b: 2}
p l.add

class OrBox
  attr_accessor :v
  def add = @v << "x"
end
q = OrBox.new
q.v ||= [1, 2]
q.v ||= [3]
p q.add, q.v

class SentBox
  attr_accessor :v, :w
  def swap = [@v.replace(["x"]), @w.transform_keys!(&:to_s)]
end
z = SentBox.new
z.send(:v=, [1, 2])
z.instance_variable_set(:@w, {a: 1})
p z.swap, z.v, z.w

Pair = Struct.new(:l, :r)
pr = Pair.new
pr.l = [1, 2]
pr[:r] = {a: 1}
pr.l.replace(["x"])
pr.r.transform_keys!(&:to_s)
p pr
