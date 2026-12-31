# The Procs a Symbol makes are one and the same in CRuby, which keeps them.
up = :upcase.to_proc
again = :upcase.to_proc
p up == again, up.eql?(again), up.equal?(again), up.hash == again.hash
p up == :downcase.to_proc, up.eql?(:downcase.to_proc), up.equal?(:downcase.to_proc)
p up != again, up != :downcase.to_proc
p up == proc { |x| x.upcase }, up == nil, up == :upcase

# as the block of a call, and out of a value whose class is known at run time
def block_of(&k) = k
p block_of(&:upcase) == up, block_of(&:upcase).equal?(block_of(&:upcase))
name = :upcase
p name.to_proc == up, block_of(&name) == up
mixed = [:upcase, 1]
p mixed[0].to_proc == up, mixed[0].to_proc.equal?(up)
p "upcase".to_sym.to_proc == up

# boxed operands
boxed = [up, 1][0]
p boxed == again, again == boxed, boxed.eql?(again), boxed.equal?(again), again.equal?(boxed)
p boxed.hash == again.hash

# containers compare by it
p [up, again].uniq.size, [up].include?(again), [up].index(again), ([up] & [again]).size, [up] == [again]
h = { up => 1 }
h[again] = 2
p h.size, h[:upcase.to_proc], h[:downcase.to_proc], h.key?(again)
Pair = Struct.new(:f, :g)
p Pair.new(up, 1) == Pair.new(again, 1)

# holders
class Holder
  attr_accessor :f
end
x = Holder.new
y = Holder.new
x.f = :size.to_proc
y.f = :size.to_proc
p x.f == y.f, x.f == up
$f = :size.to_proc
F = :size.to_proc
p $f == F, F.equal?(x.f)

# a copy, and a Proc of the program's own
p up.dup == up, up.clone == again, up.dup.equal?(up)
one = proc { 1 }
p one == proc { 1 }, one == one, one.equal?(one.dup), one == one.dup
