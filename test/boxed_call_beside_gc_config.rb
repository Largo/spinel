# A call on a value of unknown kind, of a name GC or Process has too and
# Spinel lacks there: the program's own methods answer; the module raises.
class Visitor
  attr_accessor :groups
  def config = { depth: 1 }
  def stress(x = 1) = "stressed #{x}"
end

class Plain
  def config = "plain"
end

def pair(v) = [1, v.config]

puts pair(Visitor.new).size, pair(Plain.new)[1]

[Visitor.new, Plain.new, GC].each do |x|
  begin
    r = x.config
    puts r.class
  rescue NotImplementedError, NoMethodError
    puts "Hash"
  end
end

[Visitor.new, GC].each do |x|
  begin
    v = x.stress
    puts v == false ? "no stress" : v
  rescue NotImplementedError, NoMethodError
    puts "no stress"
  end
end

def regroup(x, g)
  x.groups = g
  x.groups
end
v = Visitor.new
p regroup(v, [1, 2])
h = { v: v, m: Process, n: 3 }
p regroup(h[:v], [3])
