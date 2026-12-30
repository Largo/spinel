# default= on a Hash that a container or a parameter holds takes a default of
# another kind than its values.
def a; h = { k: { "x" => "y" }, l: { 1 => "z" } }; h[:k].default = 5; h[:l].default = :q; [h, h[:k]["n"], h[:l][9]]; end
p a
def b; h = [{ "x" => 1 }, { "x" => 2 }]; h[0].default = "s"; [h, h[0]["n"], h[1]["n"]]; end
p b
def c(x); x.default = :d; [x, x[:none]]; end
p c({ a: 1 }), c({ "a" => "b" }), c({ 1 => 2 })
def d(x); x.default = nil; [x, x[:none]]; end
p d({ a: 1 }), d(Hash.new(5))
