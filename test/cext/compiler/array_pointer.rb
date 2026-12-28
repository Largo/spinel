require_relative 'array_pointer'

p ArrayPointer.fill([1, "a", nil], 7), ArrayPointer.fill([], 7)
kept = ["x", :y, 2.5, nil]
ArrayPointer.reverse(kept)
p kept, ArrayPointer.rotate([3, 1, 2]), ArrayPointer.squares(6)
p ArrayPointer.squares(2000).each_slice(500).map(&:last), ArrayPointer.squares(0)
p ArrayPointer.twice((1..30_000).to_a).sum
rows = Array.new(40) { |i| [i, i.to_s] }
p ArrayPointer.first_of_each(rows, :first).uniq, rows.values_at(0, 7, 39)

a = [1, 2, 3, 4]
p ArrayPointer.entries(a, {[1, 11, true, 14] => "found"}), a, a.frozen?
b = [nil, nil, nil]
p ArrayPointer.between(b) { |seen| p seen; seen[2] = "ruby"; seen[0] = "lost" }, b
c = [0, "one", nil]
p ArrayPointer.between(c) { |seen| ArrayPointer.reverse(seen); ArrayPointer.fill([9], 8) }, c

class Reader
  def initialize(array) = @array = array
  def to_int = @array[0] += 1
  def to_str = "as a string"
end
d = [0]
p ArrayPointer.number(d, Reader.new(d)), d
p ArrayPointer.collect(d, %w[a b c]), d

[nil, 5, "no number"].each do |n|
  e = [1, 2]
  begin
    p ArrayPointer.leave(e, n)
  rescue ArgumentError, TypeError => error
    p error.message
  end
  p e
end
f = [1, 2]
p ArrayPointer.rescued(f), f
p ArrayPointer.text([Reader.new([])])
p ArrayPointer.fill([1, "a"].freeze, 0)
p ArrayPointer.answered(4) { [1, 2, 3] }, ArrayPointer.answered("w") { %w[a b] }, ArrayPointer.answered(0.5) { [1.5, 2.5] }
