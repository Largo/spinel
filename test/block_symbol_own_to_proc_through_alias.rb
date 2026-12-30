# The program's own Symbol#to_proc, asked of a Symbol out of an Array it was
# stored in under another name.
class Symbol
  def to_proc = proc { |x| "mine #{self} #{x}" }
end
a = [1, "x"]
b = a
b << :upcase
p a[2].to_proc.call(1)
p a[2].to_proc.lambda?
p a[2].send(:to_proc).call(2)
f = a[2].to_proc
p f.call("z")
def pass(x) = x.to_proc.call(3)
p pass(a[2])
