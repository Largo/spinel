# `k.load(*args)` where k may be Kernel: the arm of Kernel.load, whose path
# only the run knows, does not keep the program from building, with a splat
# as without one.
class Reader
  def self.load(source) = "read #{source}"
end

module Store
  def self.load(source, *rest) = [source, rest]
end

def spread(k, args) = k.load(*args)
def capture(k, name) = k.method(name)

p spread(Reader, ["a"]), spread(Store, [1, 2, 3])
p capture(Reader, "load").call("b"), capture(Store, "load").call(1)
begin
  spread(Kernel, ["no such file.rb"])
rescue NotImplementedError, LoadError
  puts "not loaded"
end
