# A Hash with keys of several kinds against a list of pairs: small tables
# without an index, larger ones with one, tombstones and closing up.
def rnd(m)
  $x = ($x * 1103515245 + 12345) & 0x7fffffff
  ($x >> 8) % m
end

def key(i)
  case i % 5
  when 0 then i
  when 1 then "s#{i}"
  when 2 then [i, "a"]
  when 3 then i + 0.5
  else "sym#{i}".to_sym
  end
end

def model_find(list, k)
  list.index { |e| e[0].eql?(k) }
end

def run(seed, range, steps)
  $x = seed
  h = { nil => 0 }
  list = [[nil, 0]]
  steps.times do |i|
    k = key(rnd(range))
    at = model_find(list, k)
    case rnd(12)
    when 0, 1, 2, 3, 4
      h[k] = i
      at ? list[at][1] = i : list << [k, i]
    when 5, 6, 7
      got = h.delete(k)
      want = at ? list.delete_at(at)[1] : nil
      return [:delete, i, k, got, want] if got != want
    when 8
      got = h.shift
      want = list.shift
      return [:shift, i, got, want] if got != want
    when 9
      h = h.dup if rnd(4) == 0
      h.delete_if { |_, v| v % 7 == 0 } if rnd(4) == 0 && (list.reject! { |e| e[1] % 7 == 0 } || true)
    when 10
      return [:get, i, k, h[k]] if h[k] != (at ? list[at][1] : nil) || h.key?(k) != !at.nil?
    when 11
      return [:walk, i, h.to_a, list] if h.to_a != list || h.size != list.size
    end
  end
  h.to_a == list ? :ok : :end
end

[8, 9, 12, 30, 200].each { |r| p (1..4).map { |s| run(s * 977 + r, r, 1500) } }

# Keys of one hash whose eql? walks, shortens and refills the Hash it is
# asked about: the walk takes the tombstones out, which moves the places.
class Clash
  attr_reader :id
  def initialize(id, &act)
    @id = id
    @act = act
  end
  def hash = 7
  def eql?(o)
    @act&.call
    o.is_a?(Clash) && o.id == @id
  end
end

def clashes(extra)
  h = {}
  extra.times { |i| h[i] = i }
  %i[a b c d].each { |s| h[Clash.new(s)] = s }
  extra.times { |i| h.delete(i) if i.even? }
  h
end

[0, 5, 40].each do |n|
  h = clashes(n)
  seen = 0
  k = Clash.new(:c) { h.each { seen += 1 } }
  p [h[k], h.fetch(k), h.key?(k), seen > 0]
  h = clashes(n)
  k = Clash.new(:c) { h.each { seen += 1 } }
  h[k] = :new
  p h.values.last(4), h.size
  h = clashes(n)
  k = Clash.new(:d) { h.each { seen += 1 } }
  p h.delete(k), h.values.last(3)
  h = clashes(n)
  gone = h.keys.find { |x| x.is_a?(Clash) && x.id == :a }
  first = true
  k = Clash.new(:c) { (first = false; h.delete(gone)) if first }
  p h.fetch(k), h.size
end

# A walk that deletes
h = clashes(30)
h.each { |k, _| h.delete(k) if k.is_a?(Integer) && k % 3 == 1 }
p h.keys.grep(Integer), h.size

# compact!, select!, clear and fill again
h = {}
50.times { |i| h[key(i)] = i % 3 == 0 ? nil : i }
p h.compact!.nil?, h.size, h.compact!, h.values.sum
h.select! { |k, _| k.is_a?(String) }
p h
h.clear
9.times { |i| h[key(i)] = i }
p h, h.compare_by_identity.size, h[3.5], h["s1"]
