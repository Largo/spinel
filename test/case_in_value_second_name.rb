# The value of a `case ... in` whose pattern binds the subject is the subject
# itself: a store of another kind through the variable it is written to is a
# store into the subject.
a = [3, 1, 2]
$g = (case a; in q then q; end)
$g << "x"
p a, $g, a.equal?($g)
h = { "a" => 1 }
$h = (case h; in r then r; end)
$h[:b] = 1
p h, $h, h.equal?($h)
c = [2.5]
@i = (case c; in [Integer] then nil; in s then s; end)
@i << 1
p c, @i, c.equal?(@i)
d = ["a"]
e = (case d; in [String] => t then t; end)
e << 2
p d, e, d.equal?(e)
