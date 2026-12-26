# `[]` on a class not known at the call, as the program loads: a class with a `[]` of its own, whose method a later
# statement makes, and a record builder's
Pair = Struct.new(:a, :b) do
  def top = "pair #{a + b}"
end
class Own
  def self.[](a, b) = new(a, b)
  def initialize(a, b)
    @a = a
    @b = b
  end
  def top = helper(@a, @b)
end
def make(k, a, b) = k[a, b]
kinds = [Pair, Own]
kinds.each do |k|
  puts make(k, 1, 2).top
rescue NoMethodError => e
  puts "#{k}: no #{e.name}"
end
class Own
  def helper(a, b) = "own #{a * b}"
end
kinds.each { |k| puts make(k, 3, 4).top }
