# the builtin initialize by a send, and by name from a method of the object
class Plain
  def again = initialize
end
p Object.new.send(:initialize), Plain.new.__send__(:initialize), Plain.new.again
class Twice < StandardError; end
e = Twice.allocate
e.send(:initialize, "msg")
p e.message
Pair = Struct.new(:a, :b)
x = Pair.allocate
x.send(:initialize, 1, 2)
p x
begin
  Plain.new.initialize
rescue NoMethodError => e
  puts e.message
end
