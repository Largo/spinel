# spinel: defer-refusals
# A call no class of its boxed receiver answers is the raise alone, and where
# the receiver runs code that needs a statement of its own, it ran twice.
def show(v)
  puts "show"
  v
end

def pair(x)
  x ? [ENV, 1] : [1, "a"]
end

begin
  pair(false).map { |y| show(y) }[0].chunk
rescue NoMethodError => e
  puts e.name.inspect
end

begin
  [ENV, 2, "x"].map { |q| puts "each"; q }[1].no_such_method
rescue NoMethodError => e
  puts e.name.inspect
end
