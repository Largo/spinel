# A global variable keeps its slot at the node that reads or writes it, and an alias can move the slots.
$a = 1
def r = $a
def w(v) = $a = v
3.times { |i| w(i); p r }
alias $b $a
def rb = $b
def wb(v) = $b = v
p rb; wb(9); p r, rb
$c = 5; $d = 6
def rd = $d
def rc = $c
p rd, rc, rd, rc
$e = 1
p rd
alias $c $e          # the slot of $c goes, and the last one moves
p rd, rc, rd
$e = 77
p rc, $c
def lp = $LOAD_PATH.size.class
p lp, lp
def so = $stdout.class
p so, so
$nope.inspect.then { p _1 }
def n = $later
p n, n
$later = 3
p n, n
def ver = $VERBOSE
p ver.inspect
$VERBOSE = nil
p ver.inspect, ver.inspect
def opw = $a += 1
p opw, opw, $a
def orw = $zz ||= 4
p orw, orw
$zz = nil
p orw
begin; raise "x"; rescue; p $!; end
def er = $!.inspect
begin; raise "y"; rescue; p er; end
p er
p defined?($zz), defined?($nopenope)
p $PROGRAM_NAME == $0
