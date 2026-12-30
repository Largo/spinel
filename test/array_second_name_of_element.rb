# An Array that is an element of another, taken out by a call that hands on
# elements, is the same object: a store of another kind of element through the
# new name is seen through the old one.
def id(x) = x

a1 = [3, 1, 2]
$g1 = [a1].max
$g1 << "x"
p a1, $g1, a1.equal?($g1)
a2 = [3, 1, 2]
$g2 = [a2].min_by { 0 }
$g2 << "x"
p a2, $g2, a2.equal?($g2)
a3 = [3.5, 1.25]
$g3 = [a3].find { true }
$g3 << 9
p a3, $g3, a3.equal?($g3)
a4 = [3, 1, 2]
$g4 = [[a4]].flatten(1)[0]
$g4 << "x"
p a4, $g4, a4.equal?($g4)
a5 = [3, 1, 2]
$g5 = [a5].map { |x| x }[0]
$g5 << "x"
p a5, $g5, a5.equal?($g5)
a6 = [3, 1, 2]
$g6 = [[a6], []].flat_map { |x| x }[0]
$g6 << "x"
p a6, $g6, a6.equal?($g6)
a7 = ["a", "b"]
$g7 = id(*[a7])
$g7 << 4
p a7, $g7, a7.equal?($g7)
a8 = [3, 1, 2]
$g8 = [[:k, a8]].find { true }[1]
$g8 << "x"
p a8, $g8, a8.equal?($g8)
a9 = [3, 1, 2]
$g9 = { k: a9 }.transform_values { |v| v }[:k]
$g9 << "x"
p a9, $g9, a9.equal?($g9)

# a row of a table, through a call that hands it on
t11 = [[3, 1, 2]]
$g11 = t11[0].itself
$g11 << "x"
p t11[0], $g11, t11[0].equal?($g11)
t12 = [[3, 1, 2]]
$g12 = b12 = loop { break t12[0] }
$g12 << "x"
p t12[0], b12, $g12
t13 = { k: [3.5, 1.25] }
@i13 = [1].inject(t13[:k]) { |m, x| m }
@i13 << 9
p t13[:k], @i13, t13[:k].equal?(@i13)

# a new Array made of the elements is not one of them
a14 = [3, 1, 2]
$g14 = [a14].max.dup
$g14 << "x"
p a14, $g14

# flatten by a depth: the Arrays below it are the same objects
class Slot
  attr_accessor :v
end
inner = [1]
slot = Slot.new
slot.v = ["z"] if inner.empty?
slot.v = [[inner]].flatten(0)[0][0]
slot.v << "s"
p inner
inner = [1]
slot.v = [[[inner]]].flatten(2)[0]
slot.v << "t"
p inner
