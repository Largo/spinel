# String#<, <=, >, >=, between? and clamp are built on String#<=>, which asks
# an object that is no String for its own <=> and turns the answer round
class Later
  def <=>(other) = other.is_a?(String) ? 7 : 0
end
class Unordered
  def <=>(other) = nil
end
class Plain
end
class Text
  def initialize(s) = @s = s
  def to_str = @s
  def <=>(other) = raise("not asked")
end

def show
  p yield
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end

show { "abc" <=> Later.new }
show { "abc" < Later.new }
show { "abc" <= Later.new }
show { "abc" > Later.new }
show { "abc" >= Later.new }
show { "abc" < Unordered.new }
show { "abc" > Plain.new }
show { "abc" < Text.new("abd") }
show { "abc" >= Text.new("abd") }

[Later.new, Unordered.new, Plain.new, Text.new("abb"), 3, nil, :abd].each do |o|
  puts o.class
  show { "abc" <=> o }
  show { "abc" < o }
  show { "abc" <= o }
  show { "abc" > o }
  show { "abc" >= o }
  show { "abc".between?(o, o) }
  show { :abc < o }
end
show { "abc".clamp(Later.new, nil).class }
show { "abc".clamp(nil, Later.new) }
