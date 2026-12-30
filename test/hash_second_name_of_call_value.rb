# A second name of a Hash that a call hands on is that same Hash: a key or a
# value of another kind stored through one name is seen by both.
class Box; attr_accessor :v; end
class Pot; attr_accessor :v; end
def id(x) = x
def handed(v) = yield(v)

h1 = { "a" => 1 }
$g1 = h1.each { }
$g1[:b] = 2
p h1, $g1, h1.equal?($g1)
h2 = { "a" => 1 }
@i2 = h2.then { |q| q }
@i2[:b] = 2
p h2, @i2, h2.equal?(@i2)
h3 = { "a" => 1 }
b3 = h3.tap { |q| q.size }
b3[:b] = 2
p h3, b3, h3.equal?(b3)
h4 = { "a" => 1 }
$g4 = ->(q) { q }.call(h4)
$g4[:b] = 2
p h4, $g4, h4.equal?($g4)
h5 = { "a" => 1 }
C5 = method(:id).call(h5)
C5[:b] = 2
p h5, C5, h5.equal?(C5)
h6 = { "a" => 1 }
$g6 = catch(:t) { throw :t, h6 }
$g6[:b] = 2
p h6, $g6, h6.equal?($g6)
h7 = { a: 1 }
b7 = Box.new
b7.v = c7 = h7
b7.v["b"] = 3
p h7, c7, b7.v
h8 = { "a" => 1 }
b8 = Pot.new
b8.v = h8
$g8 = b8.instance_variable_get(:@v)
$g8[:b] = 2
p h8, $g8, h8.equal?($g8)
h9 = { "a" => 1 }
$g9 = handed(h9) { |q| q }
$g9[:b] = 2
p h9, $g9, h9.equal?($g9)
h10 = { "a" => 1 }
$g10 = h10.merge({ "c" => 3 })
$g10[:b] = 2
p h10, $g10
