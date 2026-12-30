# A Thread and a Fiber recurse as deep as CRuby's do: a request in a Puma
# thread starts some hundred calls down and still renders nested structures.
# The .expected file has the answer of CRuby on x86-64: on ARM64 its frames
# take more of the stack, and it raises SystemStackError here.
def nested(n) = n == 0 ? 0 : [n].map { |x| nested(x - 1) + 1 }.first

p Thread.new { nested(800) }.value
p Fiber.new { nested(350) }.resume
p Thread.new { Thread.new { nested(800) }.value }.value
