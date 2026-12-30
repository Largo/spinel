# The start and the length of Array#fill convert by their to_int, for each
# kind of Array, with a value and with a block.
class Idx
  def initialize(v) = @v = v
  def to_int = @v
end
class None; end

def try(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

a = ["1", "x"]
p a.fill("f", Idx.new(0), Idx.new(1))
p a
try("strings start") { %w[a b c].fill("f", Idx.new(1)) }
try("strings back") { %w[a b c].fill("f", Idx.new(-1)) }
try("integers") { [1, 2, 3].fill(0, Idx.new(1), Idx.new(1)) }
try("floats") { [1.5, 2.5, 3.5].fill(0.5, Idx.new(1), Idx.new(1)) }
try("mixed") { [1, "a", nil].fill(0, Idx.new(1), Idx.new(1)) }
try("symbols") { %i[a b c].fill(:z, Idx.new(1), 1) }
try("rows") { [[1], [2], [3]].fill([0], Idx.new(1), Idx.new(5)) }
try("boxed") { [[1, 2, 3], 1][0].fill(0, Idx.new(1), Idx.new(1)) }
try("block") { [1, 2, 3].fill(Idx.new(1), Idx.new(1)) { |i| i * 10 } }
try("strings block") { %w[a b c].fill(Idx.new(1)) { |i| i.to_s } }
try("mixed block") { [1, "a", nil].fill(Idx.new(0), 2) { |i| i } }
try("nil length") { %w[a b c].fill("f", Idx.new(1), nil) }
try("nil start") { %w[a b c].fill("f", nil, Idx.new(1)) }
try("none") { %w[a b c].fill("f", None.new) }
try("none length") { [1, 2, 3].fill(0, 0, None.new) }
try("string start") { [1, 2, 3].fill(0, "a") }
