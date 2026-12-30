# An Array or a Hash that a constant, a global, an attribute or another
# container holds takes the elements replace gives it, of whatever kind.
$g = [1, 2]
def r = $g.replace(["r"])
r
p $g
K = [1, 2]
K.replace([1.5])
p K
class C; attr_accessor :a, :h; def initialize; @a = [1.5]; @h = { a: 1 }; end; def go; @a.replace(["r"]); @a; end; end
p C.new.go
o = C.new; o.a.replace([:s, nil]); p o.a
o.h.replace({ "x" => 1 }); p o.h
def t; h = { k: [3, 1, 2], l: [4] }; h[:k].replace(["r"]); h; end
p t
def u; h = [[3, 1], [4]]; h[0].replace([1.5]); h; end
p u
def v; h = { k: { a: 1 }, l: { a: 2 } }; h[:k].replace({ 1 => 1 }); h; end
p v
def w; h = [{ a: 1 }, { a: 2 }]; h[0].replace({ "s" => nil }); h; end
p w
R = { a: 1 }
R.replace({ "x" => :y })
p R
[[1, 2], [3]].each { |r| r.replace([:a, nil]); p r }
