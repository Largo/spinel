require_relative 'cxx_api'

c = Cxx::Counter.new(5)
p c.next, c.next
c.add("b", "a", "b").add("gr\u00fcn")
p c.words
begin
  Cxx::Counter.allocate
rescue TypeError => e
  p e.message
end
cell = Cxx::Cell.new
p cell.next, cell.next, cell.send(:hidden)
begin
  cell.hidden
rescue NoMethodError => e
  p e.message
end
begin
  cell.kept
rescue NoMethodError => e
  p e.message
end
200.times { Cxx::Counter.new(1).add("x" * 100) }
p Cxx.sorted([3, 1.5, 2]), Cxx.whole([3, 1.5, 2])
p Cxx.joined(["a", "b"]), Cxx.exchanged([1, "two", 3])
begin
  Cxx.sorted(1)
rescue TypeError => e
  p e.message
end
["abcdef", "abc", nil, "a"].each do |kind|
  p Cxx.caught(kind)
rescue ArgumentError => e
  p e.message
end
p Cxx.rescued([]), Cxx.rescued([9])
p Cxx.walked({a: 1, "b" => [2]}, [4, "five"])
p Cxx.unlocked(21)
class Named
  def to_s = "named"
  def to_str = "string"
  def ==(other) = other == "named"
end
p Cxx.texts("text"), Cxx.texts(12)
result = Cxx.texts(Named.new)
p result
p Cxx.raw, Cxx.live
p Cxx.constants.sort, Cxx::Alpha_WORD, Cxx::Beta_WORD
