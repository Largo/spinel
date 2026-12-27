# A constant given `unless defined?` it, in a library whose files all require one another and which a method loads: each
# file is asked once for what ran before the write, not once per path of requires (twelve files had more paths than any
# compile could follow).
def load_circle
  require_relative "const_unless_defined_library_circle_lib/part0"
  Circle
end
begin
  Circle
rescue NameError => e
  puts e.message
end
puts load_circle.name
puts Circle::LIMIT, Circle::LATE
puts Circle::Part0.new.number + Circle::Part11.new.number
p load_circle.constants.size
