# spinel: gc-stress
# `x.slice!(a..b)` where x is only known at run time and both ends of the
# Range are too: a mutator's arguments run before its frozen check, so the
# Range is held ahead in a box, and the Array side read that box as the Range
# itself. The program did not build.

def pick(i)
  [i, i.to_s, nil][0]
end

def none
  [1, "x", nil][2]
end

def log(name, value)
  puts name
  value
end

def try
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

def cut(x)
  x.slice!(pick(0)..pick(1))
end

def cut_open(x)
  [x.slice!(none..pick(0)), x.slice!(pick(1)..none), x.slice!(none..none)]
end

def cut_short(x)
  x.slice!(pick(-2)...pick(-1))
end

def cut_parens(x)
  x.slice!((pick(1)..pick(1)))
end

def cut_logged(x)
  log("receiver", x).slice!(log("left", pick(0))..log("right", pick(0)))
end

# every kind of Array, and a String
[[1, 2, 3], ["a", "b", "c"], [1.5, 2.5, 3.5], [:a, :b, :c], [[1], [2], [3]],
 [1, "x", nil], [], +"hello"].each do |v|
  w = v.dup
  p cut(w), w
  w = v.dup
  p cut_open(w), w
  w = v.dup
  p cut_short(w), w
  w = v.dup
  p cut_parens(w), w
end

# receiver, then the ends, each once
z = [1, "x", nil]
p cut_logged(z), z
s = +"hello"
p cut_logged(s), s

# the value not read, and the receiver behind an accessor
class Holder
  attr_accessor :a
end
h = Holder.new
h.a = +"text"
h.a = [1, "two", :three, 4.0]
h.a.slice!(pick(1)..pick(2))
p h.a
p h.a.slice!(pick(5)..pick(6)), h.a.slice!(pick(2)..pick(3)), h.a

# a frozen receiver raises, and nil and an Integer have no slice!
f = [1, "x"].freeze
try { cut(f) }
p f
try { cut("frozen") }
try { cut(nil) }
try { cut(5) }
