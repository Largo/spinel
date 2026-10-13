# A File wrapper whose each hands its block on to the File, beside calls that
# look blockless but are not: a poly `x.each(&blk)` that hands on its own
# caller's block (also around a cycle of such wrappers), and Enumerable#find's
# Enumerator arm, which runs only without a block. Neither is a blockless call of the wrapper, so its loop
# stays a plain forward. Requiring tempfile (whose Tempfile#each has this
# shape) refused every such program (#8676).
require "tmpdir"

class Lines
  include Enumerable
  def initialize(path) = @f = File.open(path)
  def each(*args, **opts, &block) = @f.each(*args, **opts, &block)
end

class Body
  def initialize(b) = @b = b
  def each(&blk) = @b.each(&blk)
end

class Outer
  def initialize(b) = @b = b
  def each(&blk) = @b.each(&blk)
end

class Inner
  def initialize(b) = @b = b
  def each(&blk) = @b.each(&blk)
end

def first_c(xs) = xs.find { |l| l.start_with?("c") }

path = File.join(Dir.tmpdir, "sp_io_each_forward_handed_on_#{Process.pid}.txt")
File.write(path, "a\nc1\nc2\n")
Body.new(["x", "y"]).each { |v| p v }
Body.new({ "k" => 1 }).each { |k, v| p [k, v] }
Body.new(Lines.new(path)).each { |l| p l }
p first_c(Lines.new(path))
p first_c(%w[b cat])
p Lines.new(path).map(&:chomp)
Outer.new(Inner.new(Outer.new(Lines.new(path)))).each { |l| p l }
Inner.new(Outer.new([1, 2])).each { |v| p v }
File.delete(path)
