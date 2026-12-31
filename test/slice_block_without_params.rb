# slice_before and slice_after take a block with no parameters, over an
# Array, a Range, a Hash and a Struct, as they take one with parameters.
h = { a: 1, b: 2 }
p h.slice_after { true }.to_a
p h.slice_before { true }.to_a
p h.slice_after { nil }.to_a
p h.slice_after { }.to_a
p h.slice_before { }.to_a
n = 0
p h.slice_after { n += 1; n == 1 }.to_a
n = 0
p h.slice_before { next false if n == 0; true }.to_a
p h.slice_after { || true }.map(&:size)
h.slice_after { true }.each { |x| p x }
p({}.slice_after { true }.to_a)
p({ "a" => 1 }.slice_before { true }.to_a)
p({ 1 => "a", :b => 2 }.slice_after { true }.to_a)
p [1, 2].slice_before { true }.to_a
p ["a", "b"].slice_after { false }.to_a
p (1..3).slice_after { true }.to_a
p [1, 2].chunk { 0 }.to_a
S = Struct.new(:x, :y)
p S.new(1, 2).slice_after { true }.to_a

class Holder
  def initialize = @h = { a: 1, b: 2 }
  def groups = @h.slice_before { true }.to_a
end
p Holder.new.groups
class Table < Hash; end
t = Table.new
t[:a] = 1
p t.slice_after { true }.to_a
begin
  h.slice_after
rescue ArgumentError => e
  puts e.message
end
