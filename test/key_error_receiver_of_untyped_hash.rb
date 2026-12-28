# KeyError#receiver of a fetch from a Hash whose type only the run gives, or with a proc handed in as the block. And
# the receiver of an earlier exception is no root of the KeyError after it: the object may be freed by then.
class Holder
  def initialize(n) = @names = ["name #{n}", n]
end

def why
  yield
rescue KeyError => e
  r = begin
    e.receiver
  rescue ArgumentError => x
    x.message
  end
  [e.message, e.key, r]
end

def missing(n)
  Holder.new(n).nothing_here
rescue NoMethodError => e
  e.name
end

def churn = Array.new(50) { |i| "s#{i}" }.size

h = { "a" => 1, "b" => "x" }
i = { 1 => 2 }
none = [nil, proc { |k| k }].first
twice = [proc { |k| [k, k] }, nil].first
v = [h, 3].first
w = [i, h].first
3.times do |n|
  p missing(n)
  churn
  p why { v.fetch("no#{n}") }
  p missing(n)
  churn
  p why { h.fetch("no#{n}", &none) }
end
p why { v.fetch(:no) }
p why { h.fetch("no") }
p why { h.send(["fetch"].first, "no") }
p why { v.fetch("no", &none) }
p why { v.fetch("no", &twice) }
p why { h.fetch("no", &twice) }
p why { i.fetch(5, &none) }
p why { i.fetch(5) }
p why { w.fetch(7) }
p why { w.fetch(1) }
p why { w.fetch_values(1, 7) }
p why { v.fetch_values("a", "n") }

# (the key's expression runs once, also where it misses)
names = %w[x y z]
syms = %i[x y z]
any = [1, "q", :r, nil]
p why { v.fetch(names.shift) }
p why { v.fetch(syms.shift) }
p why { v.fetch(any.shift) }
p why { h.fetch(names.shift) }
p names, syms, any
p v.fetch(names.shift, names.shift), names
key = "k"
begin
  v.fetch(key)
rescue KeyError => e
  p e.key.equal?(key)
end
