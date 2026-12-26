require_relative "object_data"

def attempt
  yield
rescue => e
  "#{e.class}"
end

a = ObjectData.wrap(["first", 1])
b = ObjectData.wrap("second")
3000.times { |i| ObjectData.wrap("n#{i}") }
GC.start
p ObjectData.kept(a), ObjectData.kept(b), ObjectData.kept(a)
p ObjectData.types(a)
p a.class, a == a, a == b, a.is_a?(Object), a.nil?
p a.inspect.sub(/0x\h+/, "0x"), a.instance_variables
a.instance_variable_set(:@note, "noted")
GC.start
p a.instance_variable_get(:@note), ObjectData.kept(a)
p attempt { ObjectData.wrong(a) }, attempt { ObjectData.kept(Object.new) }, attempt { ObjectData.kept("s") }
p ObjectData.on_stack(->(s) { 200.times { |i| "junk #{i}" }; GC.start; s.upcase })
p ObjectData.hidden(->(_) { 200.times { |i| "junk #{i}" }; GC.start })
p ObjectData.any_freed
p ObjectData.seed.is_a?(Integer), ObjectData.seed == ObjectData.seed
p ObjectData.file
