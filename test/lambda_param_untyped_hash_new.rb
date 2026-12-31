# A Hash made by Hash.new with a default that only a lambda or a proc fills
# has no kind of its own: the parameter that takes it is boxed, not an Integer
# nor the kind the body's stores ask for.
def size_of; a = Hash.new(0); f = ->(x) { x.size }; f.call(a); end
def filled; f = ->(x) { x[:z] = 9; x }; a = Hash.new(0); b = f.call(a); [a, b, a[:none], a.equal?(b)]; end
def counted; f = ->(x) { x["z"] += 9; x }; a = Hash.new(0); b = f.call(a); [a, b, a["none"]]; end
def by_block; f = ->(x) { x[1] << 9; x }; a = Hash.new { |h, k| h[k] = [] }; b = f.call(a); [a, b, a[5], a]; end
def appended; f = ->(x) { x[1] += "s"; x }; a = Hash.new("d"); b = f.call(a); [a, b, a[5]]; end
def in_proc; f = proc { |x| x[:c] += 1 }; a = Hash.new(0); f.(a); f[a]; f.yield(a); a; end
def merged; f = ->(x) { x.delete(:q); x.merge!({ a: 1 }) }; a = Hash.new(5); b = f.call(a); [a, b, a[:t], a.default]; end
def nil_and; f = ->(x) { x[:a] &&= nil; x }; a = Hash.new("d"); [f.call(a), a]; end
def two_kinds; f = ->(x) { x.size }; a = Hash.new(0); f.call(a) + f.call([1]); end
def empty; f = ->(x) { x.each { |k, v| p k }; x.empty? }; a = Hash.new(0); f.call(a); end
p size_of, filled, counted, by_block, appended, in_proc, merged, nil_and, two_kinds, empty
