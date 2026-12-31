# chunk, slice_before and slice_after hand their block one item, however its parameters take it apart
a = [[:a, 1], [:b, 1], [:c, 2]]
b = [["x", 1], [2, nil], [3, 4]]
h = { a: 1, b: 1, c: 2 }

p a.chunk { |*x| x }.to_a, a.chunk { |k, *r| r }.to_a, a.chunk { |k, *| k }.map { |x| x }
p a.chunk { |k, v| v }.to_a, a.chunk { |x| x[1] }.to_a, a.chunk { |(k, v)| v }.to_a
p b.chunk { |k, v| v ? true : :_separator }.to_a, b.chunk { |*r| r.size }.to_a
p [1, 2, 4, 5].chunk { |*x| x[0].even? }.to_a, [1, 2, 4].chunk { |x, *r| r }.to_a

p h.chunk { |k, v| v }.to_a, h.chunk { |x| x }.to_a, h.chunk { |k, *r| r }.to_a, h.chunk { |*x| x.size }.to_a
p h.chunk { |(k, v)| v }.map { |x, y| [x, y.size] }, h.chunk { |k, v| :_alone }.to_a.size
h.chunk { |k, v| v }.each { |v, run| p v, run }
h.chunk { |k, v| v }.each_with_index { |x, i| p x, i }
p h.chunk { |k, v| nil }.to_a, {}.chunk { |k, v| v }.to_a

p a.slice_before { |k, *r| r == [2] }.to_a, a.slice_after { |*x| x[0][1] == 1 }.to_a
p h.slice_before { |k, v| v == 2 }.to_a, h.slice_after { |k, v| v == 1 }.to_a
p [1, 2, 3].slice_after { |*x| x == [2] }.to_a, [1, 2, 3].slice_before { |x, *r| x == 2 }.to_a

p "a1b22".scan(/([a-z])(\d+)/) { |k, *r| p k, r }
"a1b22".scan(/([a-z])(\d+)/) { |*x| p x }
