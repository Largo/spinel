require_relative "struct_values"

made = StructValues.make(1, "bytes")
p made, made.class, made.type, made.payload, StructValues::VERSION
p StructValues::Pair.members
p made == StructValues::Pair.new(1, "bytes"), made.to_a
p StructValues.parts(made)
p StructValues.parts(StructValues::Pair.new(:a, [2]))
made.payload = "other"
p StructValues.parts(made)

Loud = Struct.new(:a, :b) do
  def initialize(a, b = "default")
    puts "initialize"
    super(a, b)
  end
end
p StructValues.blank(Loud), StructValues.blank(StructValues::Pair)
p StructValues.alloc(StructValues::Pair, [3, "x"])
begin
  p StructValues.alloc(StructValues::Pair, [1, 2, 3])
rescue ArgumentError => e
  p e.message
end

point = StructValues::Point.new(3, 4)
p point.describe, point.tell(1, 2), StructValues::Point.origin, StructValues::Point::DIMENSIONS
p point.is_a?(StructValues::Plain), StructValues::Same.equal?(StructValues::Point), StructValues::Point.name
p [point, "a", StructValues::Point.origin].map { |v| v.describe(nil) }
deep = StructValues::Point3.new(1, 2)
deep.z = 5
p deep, deep.describe, deep.z, deep.is_a?(StructValues::Point)
