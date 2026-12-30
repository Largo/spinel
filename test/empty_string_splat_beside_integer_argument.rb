# An empty Array of Strings splatted into a builtin that takes Integers gives
# it no argument at all, whatever its elements would be.
A = %w[a b c]
E = %w[a b].first(0)
def try(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

a = %w[a b c]
i = [1, 2, 3]
f = [1.5, 2.5]
s = +"hello"
q = [1, "a", nil]
e = %w[a b].first(0)

p a.values_at(*a.first(0))
try("values_at") { a.values_at(*e) }
try("values_at i") { i.values_at(*e) }
try("values_at f") { f.values_at(*e) }
try("values_at q") { q.values_at(*e) }
try("values_at 1") { a.values_at(*e, 1) }
try("values_at const") { A.values_at(*E) }
try("first") { a.first(*e) }
try("last") { a.last(*e) }
try("pop") { a.dup.pop(*e) }
try("shift") { a.dup.shift(*e) }
try("rotate") { a.rotate(*e) }
try("flatten") { [[1, [2]]].flatten(*e) }
try("cycle") { r = []; i.cycle(*e) { |x| r << x; break if r.size > 4 }; r }
try("round") { 1.6.round(*e) }
try("to_s") { 16.to_s(*e) }
try("to_i") { "16".to_i(*e) }
try("digits") { 16.digits(*e) }
try("permutation") { i.permutation(*e).to_a.size }
try("at") { a.at(*e) }
try("at const") { A.at(*E) }
try("fetch") { a.fetch(*e) }
try("take") { a.take(*e) }
try("take const") { A.take(*E) }
try("drop") { a.drop(*e) }
try("[]") { a[*e] }
try("slice") { a.slice(*e) }
try("string slice") { s.slice(*e) }
try("dig") { i.dig(*e) }
try("delete_at") { i.dup.delete_at(*e) }
try("step") { r = []; 1.step(*e) { |x| r << x; break if r.size > 2 }; r }
try("range step") { r = []; (1..3).step(*e) { |x| r << x }; r }
try("range first") { (1..3).first(*e) }
try("range last") { (1..3).last(*e) }
try("min") { i.min(*e) }
try("center") { s.center(9, *e) }
try("chr") { 65.chr(*e) }
try("insert") { a.dup.insert(1, *e) }
try("fill") { i.dup.fill(0, *e) }
try("union") { i.union(*e) }
try("each_slice") { i.each_slice(2, *e).to_a }
try("each_slice const") { A.each_slice(2, *E).to_a }
try("first 1") { a.first(1, *e) }
try("[] 1") { a[1, *e] }
try("fetch 1") { a.fetch(1, *e) }

# a String among them is still no Integer
one = %w[z y].first(1)
try("not empty") { a.values_at(*one) }
try("not empty take") { a.take(*one) }
try("not empty permutation") { i.permutation(*one).to_a }

# with a block, and through the set operations
try("each_slice block") { r = []; i.each_slice(2, *e) { |x| r << x }; r }
try("each_cons block") { r = []; (1..3).each_cons(2, *e) { |x| r << x }; r }
try("permutation block") { r = []; [1, 2].permutation(*e) { |x| r << x }; r }
try("upto block") { r = []; 1.upto(2, *e) { |x| r << x }; r }
try("max block") { i.max(*e) { |x, y| y <=> x } }
try("sum block") { i.sum(*e) { |x| x * 2 } }
try("mixed union") { [1, "a", 1].union(*e) }
try("difference") { [1, 1, 2].difference(*e) }
try("intersection") { f.intersection(*e) }
try("union misfit") { i.union(*one) }
try("cycle const") { r = []; A.cycle(*E) { |x| r << x; break if r.size > 3 }; r }
try("each_slice const block") { r = []; A.each_slice(2, *E) { |x| r << x }; r }

# a forwarder of any name, the receiver of more than one kind
def forward(r, m, *a, &b) = r.public_send(m, *a, &b)
p forward([3, 1], :permutation).to_a, forward([3, 1], :permutation, 1).to_a, forward(1, :succ)
forward(["a", 2], :permutation) { |x| p x }
