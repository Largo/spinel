# A def that only calls its &b or hands it on holds no Proc for it. What the methods that get the block can see is the
# same as with one: which Procs are equal, what a break ends, and that it is no block literal of the def.
def err
  yield
rescue ArgumentError, LocalJumpError => e
  "#{e.class}: #{e.message}"
end

# a callback that &b puts on comes off with the &b of the same call
$on = []
def add(&b) = $on << b
def off(&b) = $on.delete(b)
def once(&b)
  add(&b)
  off(&b)
  $on.size
end
def anon(&)
  add(&)
  off(&)
  $on.size
end
def twice(&b)
  add(&b)
  add(&b)
  $on.uniq.size
end
def taken(&b) = b
def key(&b)
  h = { taken(&b) => 1 }
  [h[taken(&b)], taken(&b) == taken(&b), taken(&b).eql?(taken(&b)), taken(&b).hash == taken(&b).hash]
end
3.times do
  $on.clear
  p once { 1 }, anon { 1 }, twice { 1 }, key { 1 }
end
two = 2.times.map { taken { 1 } }
p two[0] == two[1], two[0].equal?(two[1])

# a break ends the call that has the block, as long as it runs
def by_proc(&b) = [1, proc(&b).call]
def by_new(&b) = [2, Proc.new(&b).call]
def by_anon(&) = [3, proc(&).call]
def by_hash(&b) = [4, Hash.new(&b)[1]]
def by_send(&b) = [5, send(:by_proc, &b)]
def by_exec(&b) = [6, instance_exec(&b)]
def by_fiber(&b) = [7, Fiber.new(&b).resume]
def later(&b) = proc(&b)
def both(&b)
  f = Fiber.new(&b)
  q = taken(&b)
  [(f.resume rescue $!.class), q.call]
end
%i[by_proc by_new by_anon by_hash by_send by_exec by_fiber both].each do |m|
  2.times { puts "#{m} #{err { send(m) { break 5 } }.inspect} #{err { send(m) { next 6 } }.inspect}" }
end
puts err { later { break 1 }.call }, later { 3 }.call

# lambda takes a block that is written at its call
def lam(&b) = lambda(&b)
def lam_read(&b)
  b.call
  lambda(&b)
end
def lam_anon(&) = lambda(&)
def lam_own = lambda { |x| x }
def lam_kernel = Kernel.lambda { |x| x }
2.times do
  puts err { lam { 1 } }, err { lam_read { 1 } }, err { lam_anon { 1 } }, err { lambda(&proc { 1 }) }
  p lam_own.lambda?, lam_kernel.lambda?, lam(&-> { 1 }).lambda?, lam(&:to_s).lambda?, later { 1 }.lambda?, proc(&-> { 1 }).lambda?
end

# keywords for a call of the parameter, once Proc has a call of the program
def words(&b) = b.(1, k: 2)
def splat(&b) = b.call(*[1], **{ k: 3 })
2.times { p words { |x, k:| [x, k] }, splat { |x, k:| [x, k] } }
class Proc
  alias old_call call
  def call(*a, **k) = [:mine, a, k.size, lambda?, old_call(*a, **k)]
end
2.times { p words { |x, k:| [x, k] }, splat { |x, k:| [x, k] } }
class Proc
  alias call old_call
end
p words { |x, k:| [x, k] }, splat { |x, k:| [x, k] }
