# A builtin loop runs its block in one frame again and again. No run may see
# what an earlier one left.

# a local of the block starts as nil in each run
p [1, 2, 3].map { |x| seen ||= x; seen }
p (1..3).map { |x| y = x if x == 1; y }

# a Proc keeps the variables of its own run
procs = []
[1, 2, 3, 4].each { |x| z = x * 10; procs << -> { z += x } if x.odd? }
p procs.map(&:call), procs.map(&:call)
3.times { |i| w = i; procs << proc { w += 1 } }
p procs.last(3).map(&:call), procs.last(3).map(&:call)
b = (1..3).map { |x| t = x + 1; binding }
p b.map { |e| [e.local_variable_get(:x), e.local_variable_get(:t)] }

# next, break and redo
p [1, 2, 3].map { |x| next 0 if x == 2; x }
p [1, 2, 3].each { |x| break x * 7 if x == 2 }
tries = 0
p [1, 2].map { |x| q = (q || 0) + 1; tries += 1; redo if tries < 3; [x, q] }
def leave(a) = a.each { |x| a.each { |y| return [x, y] if x + y == 5 } }
p leave([1, 2, 3])

# pairs, too few and too many values
p [[1, 2], [3], [4, 5, 6], 7].map { |a, b| [a, b] }
p({ a: 1, b: 2 }.map { |k, v| [v, k] })
p({ a: 1, b: 2 }.select { |k, v| v > 1 })
p({ a: 1 }.transform_values { |v| m ||= v; m + 1 })
p [3, 4].each_with_index.map { |x, i| x * i }
p [1, 2, 3].inject { |s, x| r ||= s * x; r }
p "abc".each_char { |c| d ||= c; print d }
p Array.new(3) { |i| e ||= i; e }

# more locals than the loop has slots for
p [1, 2].map { |a| c = d = e = f = g = h = i = j = k = l = a; [c, d, e, f, g, h, i, j, k, l].sum }

# the same block inside itself
walk = ->(n) { [1, 2].map { |x| u = x * n; walk.(n - 1) if n > 1; u } }
p walk.(3)
def nest(n, &b) = n.zero? ? b.call(0) : [n].each { |x| nest(n - 1) { |y| v = x + y; b.call(v) } }
nest(3) { |x| p x }

# a raise out of a run, and the lines of the backtrace
2.times do |i|
  begin
    [1, 2, 3].each { |x| raise "at #{x}" if x == 2 + i }
  rescue => e
    p e.message, e.backtrace.first(2).map { |l| l[/\d+:in/] }
  end
end

# a loop that a Fiber leaves and goes on with
fs = [10, 20].map { |n| Fiber.new { 3.times { |i| o ||= n + i; Fiber.yield o }; :end } }
4.times { p fs.map(&:resume) }

# methods defined in the runs
module Tool
  %w[a b].each { |n| define_method(n) { n * 2 } }
end
p Tool.instance_methods.sort

# a loop whose block is a method's block, after more of them ran
def each_twice(a, &b) = a.each(&b) && a.each(&b)
n = 0
each_twice([1, 2]) { |x| k2 ||= x; n += k2 }
p n
