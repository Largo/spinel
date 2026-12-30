# `$g = b = a` gives a third name to one Array: a store of another kind
# through the global, or through the constant, reaches a and b too
def id(x) = x

a = [3, 1]
$g = b = a
$g << "x"
p a, b, $g, a.equal?(b), b.equal?($g)

c = [3.5, 1.25]
$h = d = id(c)
$h << 9
p c, d, $h

e = %w[a b]
$i = f = e.itself
$i.push(4)
p e, f, $i

h = [3, 1]
$j = $k = i = h
$j[0] = :k
p h, i, $j, $k

j = [3, 1]
LIST = k = j
LIST << nil << 1.5
p j, k, LIST

l = [3, 1]
$l = begin; m = l; end
$l << "x"
p l, m, $l

n = [3, 1]
$m = (o = n) || []
$m.unshift(2.5)
p n, o, $m

q = { 1 => 2 }
$n = r = q
$n[3] = 1.5
$n["y"] = :z
p q, r, $n
