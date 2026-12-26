# Two files define the same classes, one by Class.new and one by a class
# statement, and only the second is loaded: its classes have their names.
if ENV["SHELF_BUILT"] == "true"
  require_relative "class_new_or_header/built"
else
  require_relative "class_new_or_header/written"
end

begin
  Shelf::Box.new.put
rescue IOError => e
  p e, e.class, e.class.name, e.class.to_s
end
p Shelf::Box::Empty, Shelf::Box::Empty.name, Shelf::Box::Empty::INSIDE, Shelf::Box::Full.new("x")
