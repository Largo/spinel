# A global that starts nil and is written only values made from itself, `$v = $v.to_a`: the calls on it answer what
# nil's do, and the global keeps it.
$a = nil
$a = $a.to_a
p $a
$a << 1
p $a

$h = nil
$h = $h.to_h
p $h

$b = $b.to_a
p $b

$c = nil
x = $c.to_a
$c = x
p $c

$d = nil
y = $d | 1
$d = y
p $d

$e = nil
def both = $e = $e & 1
p both, $e

$f = nil
$g = nil
$f = $g.to_a
$g = $f.first
p $f, $g

$i = nil
pr = proc { $i }
$i = {}
p pr.call
