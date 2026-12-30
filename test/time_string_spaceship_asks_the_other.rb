# Time#<=> and String#<=> with a value of another class ask that value's own
# <=> and answer it turned around: as an operator, boxed, by name and inside
# an Array's <=>. A value whose <=> is Object's says nothing, so nil.
class Later
  def initialize(v = 1) = @v = v
  def <=>(other) = @v
end
class Plain; end
class Table < Hash
  def <=>(other) = 1
end
class List < Array
  def <=>(other) = -1
end
class Mutual
  def <=>(other) = other <=> self
end
class Always
  def ==(other) = true
end

class Counted
  def <=>(other) = (puts "asked"; nil)
end

def try(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message.gsub(/#<(\w+)[^>]*>/) { "a #$1" }}"
end

t = Time.at(0)
try("time, object") { t <=> Later.new }
try("time, less") { t <=> Later.new(-5) }
try("time, equal") { t <=> Later.new(0) }
try("time, no answer") { t <=> Later.new(nil) }
try("time, float") { t <=> Later.new(0.5) }
try("time, big") { t <=> Later.new(2**70) }
try("time, plain") { t <=> Plain.new }
try("time, table") { t <=> Table.new }
try("time, list") { t <=> List.new }
try("time, always") { t <=> Always.new }
try("time, mutual") { t <=> Mutual.new }
try("time == mutual") { t == Mutual.new }
try("time < mutual") { t < Mutual.new }
try("string, mutual") { "a" <=> Mutual.new }
try("string < mutual") { "a" < Mutual.new }
try("string, asked once") { "a" <=> Counted.new }
try("time, asked once") { t <=> Counted.new }
try("time, number") { t <=> 5 }
try("time, string") { t <=> "x" }
try("time, nil") { t <=> nil }
try("time <") { t < Later.new }
try("time >") { t > Later.new }
try("time < plain") { t < Plain.new }
try("time == 0") { t == Later.new(0) }
try("time == 1") { t == Later.new }
try("time between") { t.between?(Later.new(-1), Later.new(1)) }

try("string, table") { "a" <=> Table.new }
try("string, list") { "a" <=> List.new }
try("string, plain") { "a" <=> Plain.new }
try("string, number") { "a" <=> 5 }
try("string > table") { "a" > Table.new }

others = [Later.new, Later.new(nil), Plain.new, Table.new, List.new, 5, nil]
boxed = [Time.at(0), "a", 1]
others.each_with_index do |o, i|
  try("time #{i}") { Time.at(0) <=> o }
  try("boxed time #{i}") { boxed[0] <=> o }
  try("string #{i}") { "a" <=> o }
  try("boxed string #{i}") { boxed[1] <=> o }
end
try("send") { Time.at(0).public_send(:<=>, Later.new) }
try("method") { Time.at(0).method(:<=>).call(Later.new) }
try("arrays") { [Time.at(0)] <=> [Later.new] }
p t <=> Time.at(1), Time.at(1) <=> t, t <=> Time.at(0)
