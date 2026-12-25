# one read of a constant, again after the constants or the ancestors change
require "tmpdir"
A = 1
module M; end
class C
  def bare = B
  def path = M::X
  def top = A
end
def try
  yield
rescue NameError => e
  e.class
end
c = C.new
p try { c.bare }
B = :object
2.times { p c.bare }
module Mixed; B = :mixed; end
class C; include Mixed; end
2.times { p c.bare }
C::B = :own
2.times { p c.bare }
C.send(:remove_const, :B)
2.times { p c.bare }
p try { c.path }
module M; X = "x"; end
2.times { p c.path }
$stderr = File.open(File::NULL, "w")
M.const_set(:X, "y")
A = 2
$stderr = STDERR
GC.start
p c.path, c.top
M.send(:private_constant, :X)
p try { c.path }
M.send(:public_constant, :X)
p c.path
M.send(:remove_const, :X)
p try { c.path }
def M.const_missing(n) = [:missing, n]
2.times { p c.path }

# one node for several scopes
body = proc { K }
class D; K = :d; end
class E; K = :e; end
p [D, E, D].map { |k| k.class_eval("K") }
p [D, E, D].map { |k| k::K }
def under(k) = k::K
p under(D), under(E), under(D), try { under(M) }
p try { body.call }

# a value that nothing but the constant holds
S = +"kept"
3.times { S << "!"; GC.start }
p S

# an autoload: the file runs at the first read, and its constant is there after it
Dir.mktmpdir do |d|
  File.write("#{d}/auto_part.rb", "sleep 0.05\nmodule Auto\n  PART = 1\n  sleep 0.05\n  DONE = 2\nend\n")
  autoload :Auto, "#{d}/auto_part.rb"
  p 4.times.map { Thread.new { Auto::DONE } }.map(&:value)
  2.times { p Auto::PART }
end
p String, Comparable
Object.send(:remove_const, :Comparable)
p try { Comparable }
