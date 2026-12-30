# An empty Hash made at run time (to_h of an empty list, of nil or of an empty
# Range held as a box, Hash[] of one) takes a key of any kind afterwards.
def t(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue TypeError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

a = Hash.new(-1)
a = a.min_by(0) { |k, v| k.to_s }.to_h
p(a["h"] = 8)
p a
t("no default") { [a["zz"], a.default] }

b = Hash.new(-1)
b = b.max_by(0) { |k, v| v }.to_h
t("Integer key") { b[3] = 8; b[2.5] = :x; b }
c = {}
c = c.min_by(0) { |k, v| k.to_s }.to_h
t("Symbol key") { c[:q] = 8; c["q"] = 9; c }
d = Hash.new(-1)
d = d.partition { |k, v| v }.first.to_h
t("partition") { d[[1, 2]] = 8; d.merge("x" => 1) }
e = Hash.new(-1)
e = e.minmax_by { |k, v| k.to_s }.compact.to_h
t("minmax_by") { e[nil] = 8; e }

n = [[1, 2], nil][1]
n = n.to_h
t("nil") { n["h"] = 8; n }
r = [[1, 2], (3...3)][1]
r = r.to_h
t("Range") { r["h"] = 8; r }
s = [3, ("b".."a")][1]
s = s.to_h
t("String Range") { s["h"] = 8; s }

h = [[1, 2], []][1]
h = Hash[h]
t("Hash[]") { h["h"] = 8; h }
m = [{}, 3][0]
m = Hash[m]
t("Hash[{}]") { m["h"] = 8; m }
x = [[], 3][0]
l = Hash[*x]
t("Hash[*x]") { l["h"] = 8; l }

class Box
  attr_accessor :map
  def initialize
    @map = Hash.new(0)
  end

  def trim(k)
    @map = @map.min_by(k) { |key, v| v }.to_h
  end
end
o = Box.new
o.trim(0)
o.map["a"] = 1
o.map[2] = 3
p o.map, o.map["a"], o.map[2], o.map[:zz]
o.trim(1)
p o.map

def options(**kw) = kw
p options(**[[1], []][1].to_h)
p [3, []][1].to_h == {}, [3, nil][1].to_h.empty?
