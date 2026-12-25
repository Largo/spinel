require_relative 'own_pointers'

words = %w[one three two fourteen six]
p OwnPointers.on_stack(words)
p OwnPointers.on_heap(words)
p OwnPointers.inside(words)
p OwnPointers.from_protect(4)
p OwnPointers.from_ensure(5)
p OwnPointers.from_rescue(6)

# A block that outlives the call that made it holds its data: nothing else does.
class BlockKeeper
  def keep(&block)
    @block = block
    nil
  end

  def call(value) = @block.call(value)
end

def kept(data)
  keeper = BlockKeeper.new
  OwnPointers.into(keeper, true, data)
  keeper
end
small = kept(String.new("small"))
large = kept(String.new("large " * 1000))
list = kept([])
junk = nil
200.times { |i| junk = "junk #{i}" * 50 }
GC.start
300.times { |i| junk = "junk junk #{i}" * 400 }
p small.call(" and more")
p large.call("and more").size
p list.call(1), list.call("two")
p OwnPointers.into(%w[a b], false, [])
