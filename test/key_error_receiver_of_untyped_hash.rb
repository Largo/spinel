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

# the receiver is the Hash asked, not a copy of its elements in another kind of Hash
fz = { "a" => [1] }.freeze
f = [{ "a" => 1 }, fz, 3][1]
begin
  f.fetch("x", &none)
rescue KeyError => e
  p e.receiver.equal?(fz), e.receiver.frozen?
end
begin
  v.fetch("new", &none)
rescue KeyError => e
  p e.receiver.equal?(v)
  e.receiver["new"] = 2
  retry
end
p v
def fetch_or(h, k, &b) = h.fetch(k, &b)
[v, i, f].each do |x|
  fetch_or(x, :q)
rescue KeyError => e
  p e.receiver.equal?(x)
end
[v, i, f].each do |x|
  begin
    x.fetch_values(:q, &none)
  rescue KeyError => e
    p e.receiver.equal?(x)
  end
  x.fetch_values(:q)
rescue KeyError => e
  p e.receiver.equal?(x)
end

# (what the key's inspect raises and rescues has a receiver of its own, or none)
KEPT = KeyError.new("kept", receiver: :mine, key: :k)
class Raises
  def initialize(e) = @e = e
  def inspect
    raise @e
  rescue StandardError => e
    begin
      "Raises(#{e.class} #{e.receiver.inspect})"
    rescue ArgumentError => a
      "Raises(#{e.class}: #{a.message})"
    end
  end
end
[KEPT, NameError.new("n", receiver: :own), FrozenError.new("f", receiver: :own), KeyError.new("k"), NameError.new("n")].each do |e|
  [v, h].each do |x|
    x.fetch(Raises.new(e))
  rescue KeyError => x
    puts x.message
  end
end
p why { h.fetch(Raises.new(KEPT)) }.last, KEPT.receiver
