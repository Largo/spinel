require_relative "object_flags"

# RBASIC's flags and the FL_* macros
class Program; end
box = ObjectFlags::Box.new
other = ObjectFlags::Box.new
p ObjectFlags.marked(box)
ObjectFlags.mark(box)
p ObjectFlags.marked(box), ObjectFlags.marked(other)
GC.start
200.times { |i| ObjectFlags.mark(ObjectFlags::Box.new) if i.odd? }
p ObjectFlags.marked(box)
p ObjectFlags.marked(ObjectFlags.copy_marks(box, other))
ObjectFlags.unmark(box)
p ObjectFlags.marked(box)
p box.instance_variables
p ObjectFlags.immediate
p [box, box.freeze, [1], { a: 1 }, "text".dup, Program.new].map { |object| ObjectFlags.type_bits(object) }
p ObjectFlags.marked(box)
p [0, -1, nil, 1].map { |number| ObjectFlags.digit(number) }
p ObjectFlags.sizes
