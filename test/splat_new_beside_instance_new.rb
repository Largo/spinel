# An instance method named `new` of one class does not take the splat of a
# builtin class value's new: `k.new(*a)` with k = File opens the file.
class Maker
  def new(*args) = args.size
end

def make(k, a) = k.new(*a)

p make(Maker.new, [1, 2])
p make(String, ["abc"])
f = make(File, [__FILE__])
p f.class
f.close
g = make(File, [__FILE__, "r"])
puts g.gets
g.close
begin
  make(File, [])
rescue ArgumentError => e
  puts e.message
end
