# A block's or a lambda's parameter that holds a caller's Hash: replace, default=
# and a store of an Array or a Hash widen the Hash where it is made.
def y1; h = { "x" => "y" }; yield h; h; end
p y1 { |x| x.default = 5 }
p y1 { |x| x[:n] = x[:n].to_a + [1] }
p y1 { |x| x[:self] = x.dup }
p y1 { |x| x.replace({ s: nil }) }
def y2; h = { 1 => 2 }; yield h; h; end
p y2 { |x| x[:n] = x[:n].to_a + [1] }
p y2 { |x| x.replace({ s: nil }) }
def y3; h = { 1 => 2 }; yield h; h; end
p y3 { |x| x.each { |k, v| x[k] = nil } }
def t; h = { 1 => "a" }; f = ->(x) { x.replace({ s: nil }); x }; g = f.call(h); [h, g]; end
p t
def u; h = { "x" => "y" }; f = ->(x) { x.default = 5; x[:self] = x.dup; x }; g = f.call(h); [h, g, h["q"]]; end
p u
def v; h = { "x" => :y }; f = ->(x) { x[:n] = x[:n].to_a + [1]; x }; g = f.call(h); [h, g]; end
p v
