# A Hash in an instance variable that is written again from itself is known
# to be a Hash only once the types have settled: its each_slice, each_cons,
# each_entry, slice_when and the like walk its pairs all the same.
class Held
  attr_accessor :h

  def initialize
    @h = {a: 1, b: 2, c: 3}
  end

  def flip
    @h = @h.to_a.reverse.to_h
    self
  end

  def fill(v)
    @h.each_key { |k| @h[k] = v }
    self
  end

  def slices
    p @h.each_slice(2).to_a
    p @h.each_slice(2)
    p @h.each_slice(2).size
    p @h.each_slice(2).map { |x| x.size }
    p @h.each_slice(2).with_index.to_a
    @h.each_slice(2) { |x| p x }
    p(@h.each_slice(2) { |(k, v), y| p [k, v, y] })
    @h.each_slice(2) { |x| p x; break }
    p(@h.each_slice(2) { |x| break x.first })
  end

  def conses
    p @h.each_cons(2).to_a
    p @h.each_cons(2).map { |x, y| [y, x] }
    @h.each_cons(2) { |x, y| p [x, y] }
    p(@h.each_cons(3) { |x| p x })
    p(@h.each_cons(2) { |x| break x.last })
  end

  def entries
    p @h.each_entry.to_a
    p @h.each_entry
    p(@h.each_entry { |x| p x })
    @h.each_entry { |k, v| p [k, v] }
  end

  def runs
    p @h.chunk_while { |x, y| x[1] == y[1] }.to_a
    p @h.slice_when { |x, y| x[1] != y[1] }.to_a
    p @h.slice_before { |x| x[1] == 2 }.to_a
    p @h.slice_after { |x| x[1] == 2 }.to_a
  end

  def all
    slices
    conses
    entries
    runs
  end
end

held = Held.new
held.all
held.flip.all
held.fill(7).all
p held.h
p held.h.each_slice(2).to_a
held.h.each_cons(2) { |a, b| p a, b }

$g = {1 => 1.5, 2 => 2.5}
def global_walks
  p $g.each_slice(1).to_a
  $g.each_cons(2) { |a, b| p a, b }
  $g = $g.to_a.reverse.to_h
end
global_walks
global_walks

class Shared
  @@h = {"x" => 1, "y" => 2}
  def self.walk
    p @@h.each_slice(1).to_a
    p @@h.chunk_while { |a, b| a[1] + 1 == b[1] }.to_a
    @@h.each_cons(2) { |a, b| p a, b }
    @@h = @@h.to_a.reverse.to_h
  end
end
Shared.walk
Shared.walk

# a parameter, and a block that leaves the walk with a value of its own
def walk(h)
  h.each_slice(2) { |x| p x; break }
  p(h.each_cons(2) { |x| p x; break })
  p(h.each_slice(1) { |x| break x })
end
walk({a: 1, b: 2, c: 3})
