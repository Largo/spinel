# default_proc= on a Hash that a parameter, an attribute, a global, a constant
# or another container holds.
def m(x); x.default_proc = ->(h, k) { k.to_s }; x[:q]; end
p m({ a: 1 })
class C; attr_accessor :h; def initialize; @h = { a: 1 }; end; def go; @h.default_proc = ->(h, k) { k.to_s }; @h[:q]; end; end
p C.new.go
c = C.new; c.h.default_proc = proc { |h, k| h[k] = 5 }; p c.h[:q], c.h
H = { a: 1 }
H.default_proc = ->(h, k) { k.to_s }
p H[:q]
$h = { "a" => 1 }
$h.default_proc = ->(h, k) { k * 2 }
p $h["q"]
def u; h = [{ a: 1 }, { a: 2 }]; h[0].default_proc = ->(h, k) { k.to_s }; [h[0][:q], h]; end
p u
def v; h = { k: { a: 1 } }; h[:k].default_proc = ->(h, k) { k.to_s }; [h[:k][:q], h]; end
p v
def cleared(x); x.default_proc = nil; x[:q]; end
p cleared({ a: 1 }), cleared(Hash.new { |h, k| k })
def either(x, f) = (x.default_proc = f)
begin; either({ a: 1 }, 5); rescue TypeError => e; puts e.message; end
begin; either({ "a" => 1 }.freeze, proc { }); rescue FrozenError => e; puts e.message; end
begin; either([1], proc { }); rescue NoMethodError => e; puts e.message; end
begin; either({ 1 => 2 }, ->(a) { a }); rescue TypeError => e; puts e.message; end
