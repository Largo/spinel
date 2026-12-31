# A method the program gives nil, named as one of a Hash's or an Array's own,
# runs where the holder of the Hash or the Array is nil.
class NilClass
  def each_slice(n) = "none by #{n}"
  def zip(a) = a.size
  def slice_when = 7
end
class Holder
  def initialize = @h = nil
  def fill = (@h = { 1 => 2 }; self)
  def slices = @h.each_slice(2)
  def slices_block = @h.each_slice(2) { |x| p x }
  def zipped = @h.zip([5])
  def runs = @h.slice_when { |a, b| true }
end
o = Holder.new
p o.slices, o.slices_block, o.zipped, o.runs
o.fill
p o.slices.to_a, o.slices_block, o.zipped, o.runs.to_a
class NilClass
  def size = 0
  def fetch(k) = k + 1
  def first = "no first"
  def include?(x) = x
  def sum = 0.5
  def reverse_each = "no walk"
end
class Both
  def initialize = @h = @a = nil
  def fill = (@h = { 1 => 2 }; @a = [3, 4]; self)
  def hash = [@h.size, @h.fetch(1), @h.first, @h.include?(1), @h.sum { |k, v| v }]
  def array = [@a.size, @a.fetch(1), @a.first, @a.include?(3), @a.sum, @a.reverse_each { |x| p x }]
end
b = Both.new
p b.hash, b.array
b.fill
p b.hash, b.array
