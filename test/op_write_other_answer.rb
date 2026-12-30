# `x op= v` whose operator answers another kind than x holds, or that x's own update has no form for: a String's `*` and
# `%` on a global, an Array's `*` with a separator, its `<<`, `|` and `+` with an Array of another kind, a Proc's
# composition, a Range's `%`.
def try(n)
  r = yield
  puts "#{n}: #{r.inspect}"
rescue TypeError, NoMethodError => e
  puts "#{n}: #{e.class}: #{e.message}"
end

$s = "a"
$s *= 2
p $s
$s %= 5
p $s
$t = "%s-%p"
$t %= [1, :b]
p $t
def tripled = $s *= 3
p tripled, $s
$u = +"a"
$u <<= "b"
p $u
try(:minus) { $s -= 1 }
try(:times_nil) { $s *= nil }
p $s

$a = [1, 2]
$a += ["x"]
p $a
$b = [1, 2]
$b |= ["x"]
p $b
$c = [1, 2]
$c <<= 3
$c <<= "x"
p $c
$d = [1, 2]
$d *= ","
p $d
$e = [[1], [2]]
$e *= "-"
p $e

class K
  @@c = [1, 2]
  @@s = "b%s"
  def ivars
    @a = [1, 2]
    @a <<= "x"
    @b = ["a", "b"]
    @b *= "-"
    @s = +"a"
    @s <<= "b"
    @f = "b%s"
    @f %= nil
    [@a, @b, @s, @f]
  end
  def cvars
    @@c <<= "x"
    @@s %= nil
    [@@c, @@s]
  end
end
p K.new.ivars, K.new.cvars

def locals(sep)
  a = [1, 2]
  a |= ["x"]
  b = [1, 2]
  b *= sep
  c = [1, 2]
  c <<= 3
  d = [1, 2]
  d <<= "x"
  e = (1..9)
  e %= 3
  f = ->(x) { x + 1 }
  f >>= ->(x) { x * 2 }
  g = ->(x) { x + 1 }
  g <<= ->(x) { x * 2 }
  [a, b, c, d, e, f.call(3), g.call(3)]
end
p locals(","), locals("-")
$f = ->(x) { x + 1 }
$f >>= ->(x) { x * 2 }
p $f.call(4)

# nil's logic operators, on a variable only nil is written to
$n = nil
p $n | 1
p(($n |= 1).class, $n)
def flag = $m |= true
$m = nil
p flag, $m
$o = nil
p($o &= 1, $o)
class Flags
  @@f = nil
  def set(v) = @@f |= v
end
p Flags.new.set(1)
class Marks
  @@m = nil
  def self.mark
    a = (@@m |= 1)
    @@m &= false
    [a, @@m]
  end
end
p Marks.mark
