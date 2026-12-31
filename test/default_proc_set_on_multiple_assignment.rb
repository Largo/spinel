# `a, b = {...}, {...}` then default_proc=: each literal is built for the values its Proc answers.
a, b = { 1 => 2 }, 5
a.default_proc = proc { |h, k| k }
p a["zz"], a[1], a, b

def two
  x, y = { 1 => "a" }, { 2 => 3 }
  x.default_proc = proc { |h, k| k }
  y.default_proc = proc { |h, k| h[k] = k.to_s }
  p x, x[5], y[7], y
end
two

s, *t = { a: 1 }, 4, 5
s.default_proc = proc { |h, k| k.to_s }
p s[:a], s[:b], t
(u, v), w = [{ 7 => 8 }, 2], { "k" => 1.5 }
w.default_proc = proc { |h, k| nil }
p u, v, w["k"], w["z"]
