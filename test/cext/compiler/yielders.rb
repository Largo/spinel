require_relative 'yielders'

numbers = Enumerator.new do |yielder|
  fiber = Fiber.current
  yielder << CextYielders.same(yielder, fiber)
  yielder << CextYielders.same(yielder, yielder)
  yielder << CextYielders.names(yielder, fiber)
  yielder << CextYielders.names(fiber, yielder)
  yielder << CextYielders.both(yielder, fiber)
  yielder << CextYielders.pushed(yielder, 7)
end
7.times { p numbers.next }
