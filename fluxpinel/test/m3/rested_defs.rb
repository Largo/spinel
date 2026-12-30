# The body of a def of a required file that no call uses for some collections goes back to source text, and the next call
# parses it again (src/tree.c). What something still has of a body stays
require_relative "lib_rested_defs/lib"

def rest(n = 4) = n.times { GC.start }

r = Rested.new
r.log = []
child = RestedChild.new

# the same answers before and after the rest, and after the next one
runs = 4.times.map do
  a = [r.plain(1), r.plain(1, 2, 3, k: 4), child.plain(9), r.passes(5, k: 2), 20.times.map { |i| r.plain(i)[4] }.uniq, r.names]
  rest
  a
end
p runs.first, runs.uniq.size

# objects of the literals
t, x, o = r.text, r.regexp, r.once("q")
rest
p t.equal?(r.text), x.equal?(r.regexp), o.equal?(r.once("other")), r.once("z").source, x.match("a12#x")[1]

# a Proc and a Binding keep the block that they have
add = r.adder(3)
b1, b2 = r.scope(4), r.own_scope(8)
rest
p add.call(1), add.call(2), r.adder(1).call(5), r.later, r.later(6)
p b1.local_variables.first(4), b1.local_variable_get(:own), b1.eval("[inner, own, n]"), b2.eval("twice + n"), b2.receiver.equal?(r)
rest
p b1.eval("own += 1"), b1.local_variable_get(:own), r.scope(1).local_variable_get(:inner)

# a def in a def, and a class
k = r.defines
rest
p r.inner(1), k.new.go { |v| v }, r.singleton_methods.sort

# a def that runs while it rests: in a Fiber, in a thread, and below the collections
e = r.walk
p e.next, e.next
rest
p e.next, r.walk { |v| rest(1) if v == 3 }, e.next
rest
p e.next, e.next, (e.next rescue $!.class)

q, out = Queue.new, []
th = Thread.new { r.waits(q, out) }
rest
q << 10
rest
q << :one << :two
p th.value, out
p r.deep(5) { rest; [:bottom] }, r.deep(2) { [:b] }

r.outer_call { rest; r.log << r.plain(2)[0] }
rest
p r.log
r.outer_call { }
p r.log.size

# an error that shows its place
2.times do
  r.missing_name
rescue NoMethodError => err
  rest
  p err.name, err.receiver, err.message[/no_such_\w+/], err.backtrace.first[/lib\.rb:\d+/]
  puts err.detailed_message(highlight: false).lines.last(2)
end

# an exception that is there longer than the call
errs = [5, -1].map do |v|
  r.raises(v)
rescue ArgumentError, FrozenError => err
  err
end
rest
junk = 200.times.map { |i| eval("def junk#{i}(a) = [a + #{i}, [1, 2, 3].size]; #{i}") }
p junk.size, errs.map { |x| x.backtrace_locations.first.lineno }, errs.map(&:message)
p Rested.instance_method(:plain).source_location[1], Rested.instance_method(:plain).parameters

# parameters
w = RestedParams.new
shapes = 3.times.map { [w.method(:shape).parameters, w.method(:shape).arity, w.method(:empty).arity].tap { rest } }
p shapes.first, shapes.uniq.size
by, list = w.lazy(4)
rest
p by.call(3), list, w.seen.call, by.parameters, by.source_location[1], w.lazy(5, 1, 2, z: 3)[2..]
rest
p by.binding.local_variables.sort, by.binding.local_variable_get(:a), w.passes(1, k: 2)
rest
p w.passes(1, k: 2), w.empty(1), w.nest, w.nested
rest
p w.nested, w.nested(1), w.nest(2)

# many threads that call defs while others collect
p 4.times.map { |i| Thread.new { 40.times.map { |j| GC.start if j % 9 == i; r.plain(j, k: i)[0, 5] }.last } }.map(&:value)
if Process.respond_to?(:fork)
  rest
  pid = fork { rest; r.plain(3)[0] == 3 && r.text == "a frozen literal" or exit!(1); $stdout.flush; exit!(0) }
  p Process.wait2(pid)[1].success?
end
