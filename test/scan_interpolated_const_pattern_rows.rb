# scan with a constant bound to an interpolated Regexp that captures: a block
# over its rows destructures each capture row, as with the literal itself. The
# rows were taken for whole-match Strings while the constant's type was not
# yet known, so `|k, v|` bound the row to k and nil to v (Liquid's tag
# attributes, `key: value`).
Q = /a/
TA = /(\w+):\s*(#{Q})/
"w: a".scan(TA).each { |k, v| p [k, v] }
x = "w: a, z: a".scan(TA)
x.each { |k, v| p [k, v] }
p x
TB = /\w+:\s*#{Q}/
"w: a".scan(TB).each { |m| p m }
def f(re) = "abc".scan(re)
def g(re) = "a1b2".scan(re).map { |m| m.upcase }
p g(/[a-z]/)
