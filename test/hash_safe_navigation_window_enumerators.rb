# each_slice, each_cons, each_entry and the run groupings of a Hash called with
# `&.`: the Enumerator, or what the block form answers, and nil for a nil.
def pairs(h)
  p h&.each_slice(2)&.to_a, h&.each_cons(1)&.to_a, h&.each_entry&.to_a
  p h&.each_slice(1), h&.each_cons(2), h&.each_slice(2)&.map(&:size)
  p h&.chunk_while { true }&.to_a, h&.slice_when { true }&.to_a
  p h&.slice_before { |k, v| v == 2 }&.to_a, h&.slice_after { |k, v| v }&.to_a
  p h&.each_slice(2) { }, h&.each_with_index&.to_a
end
pairs({ x: 1, y: 2 })
pairs(nil)

class Box
  attr_accessor :h
  def initialize(h) = @h = h
  def slices = @h&.each_slice(2)&.to_a
  def one = @h&.each_entry&.first
end
[Box.new({ 1 => "a" }), Box.new(nil)].each { |b| p b.slices, b.one, b.h&.each_slice(1).to_a }

$table = { "a" => 1.5 }
2.times { p $table&.each_slice(1)&.to_a; $table = nil }

h = { x: 1, y: 2 }
p h&.each_slice(2).to_a
p h&.each_slice(1)&.with_index&.to_a
