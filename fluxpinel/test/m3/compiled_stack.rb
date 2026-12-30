# The compiler runs on the stack of the program: what it does with little of it left. Each method is hot, and reaches a
# piece that is not compiled yet near the end of the stack.
def down(n, d, m)
  $depth = n
  return send(m, n) if n == d
  down(n + 1, d, m) + 1
end
def try(d, m)
  down(0, d, m)
rescue SystemStackError
  0
end
def id(n) = n
150.times do |j|
  eval "def leaf#{j}(n); return 1 if n < 0; x = id(n); y = id(x) + id(n); x == y ? 1 : 2; end"
  60.times { send(:"leaf#{j}", -1) }
end
2.times { try(-1, :id) }
max = $depth
150.times { |j| try(max - j, :"leaf#{j}") }
p 150.times.map { |j| send(:"leaf#{j}", 3) }.uniq

r = Fiber.new do
  try(-1, :id)
  top = $depth
  150.times { |j| try(top - j, :"leaf#{j}") }
  150.times.map { |j| send(:"leaf#{j}", 4) }.uniq
end.resume
p r
