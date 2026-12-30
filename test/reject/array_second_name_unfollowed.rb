# spinel: reject-unsupported: an Array[Integer] that another name may hold is written to `$g`, which holds a general Array: the write would convert it into a copy, and the store at line 8 would reach only one of the two
# The Array that the ivar of an instance_eval's block holds is not followed
# back to `a`. Converting it for $g would make a copy, and `a` would not see
# the String.
class Pot; end
a = [3, 1, 2]
$g = Pot.new.instance_eval { @v = a; @v }
$g << "x"
p a, $g
