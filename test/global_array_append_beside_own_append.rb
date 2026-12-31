# `<<` on an Array in a global, a class variable or a constant, in a program with a class that defines `<<` too
# (Set, which defines one, is enough).
class Log
  attr_reader :lines
  def initialize = @lines = 0
  def <<(line)
    @lines += 1
    self
  end
end
$log = Log.new
$log << "a" << "b"
p $log.lines, Set[1, 2] << "x"

$ints = [4]
$ints << "zz"
p $ints
$floats = [1.5]
$floats << "x" << 3
p $floats
$none = []
$none << 1
$none << "one"
p $none

LIST = [1]
LIST << :a
p LIST

class Keeper
  @@all = [4]
  NAMES = [5]
  def add(x)
    @@all << x
    NAMES << x
    [@@all, NAMES]
  end
end
p Keeper.new.add("zz")

$n = 4
p $n << 1
$s = +"a"
$s << "b"
p $s
