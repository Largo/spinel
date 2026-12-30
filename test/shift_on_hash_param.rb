# Hash answers shift as an Array does: a parameter that takes a Hash, or has
# one as its default, stays a Hash.
def m(x: Hash.new(0)); x.shift; x; end
p m
def m(x = Hash.new(0)); x.shift; x; end
p m
def m(x: {}); x.shift; x; end
p m
def m(x = {}); x.shift; x; end
p m
def m(x: Hash.new(0)); x[:k] += 1; x.shift; x; end
p m
def m(x = Hash.new { |h, k| h[k] = 1 }); x.shift; x; end
p m
def m(x: Hash.new); x.shift; x; end
p m
def m(x: Hash.new("s")); x.shift; x; end
p m
def m(x: Array.new(2)); x.shift; x; end
p m
def m(x: []); x.shift; x; end
p m
def m(x); x.shift; x; end; p m({}), m(Hash.new(0))
def m(x); x.shift; x; end; p m({ a: 1 })
def m(x); x.shift; x; end; p m({ a: 1 }), m([1, 2])
def m(x = { a: 1 }); x.shift; end; p m
def m(x: { a: 1 }); y = x.shift; [x, y]; end; p m, m(x: { "b" => 2 })
def m(x); while (a = x.shift); p a; end; end; m({ a: 1, b: 2 }); m({})
