require_relative 'copied'

class CopiedToo < Copied
end

# no copy here has a receiver of unknown class: the runtime alone runs initialize_copy
3.times do |i|
  c = Copied.new("a#{i}", 2**70)
  p c.dup.a, c.clone.b
  t = CopiedToo.new("t#{i}", i)
  p t.dup.a, t.clone.b
  p Copied.new("a", "b#{i}") { |v| v + " of the block" }.b
  block = proc { |v| v * 2 }
  p Copied.new("a", "b#{i}", &block).b, CopiedToo.new("a", "b#{i}") { |v| [v] }.b
end
