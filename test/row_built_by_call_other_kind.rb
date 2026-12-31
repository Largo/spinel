# A row that a call builds, in an Array or a Hash, takes an element of another
# kind, as a row written as a literal does.
def a0; t = [Array.new(2) { |i| i.to_s }, Array.new(2) { |i| i.to_s }]; t[0] << :q; t; end
def h0; t = { k: Array.new(2) { |i| i.to_s } }; t[:k].push(:q); t; end
p a0, h0
def a1; t = [Array.new(2, 0), Array.new(2, 0)]; t[0] << :q; t; end
def h1; t = { k: Array.new(2, 0) }; t[:k].push(:q); t; end
p a1, h1
def a2; t = [[1, 2].map { |x| x + 1 }, [1, 2].map { |x| x + 1 }]; t[0] << :q; t; end
def h2; t = { k: [1, 2].map { |x| x + 1 } }; t[:k].push(:q); t; end
p a2, h2
def a3; t = [[1, 2].dup, [1, 2].dup]; t[0] << :q; t; end
def h3; t = { k: [1, 2].dup }; t[:k].push(:q); t; end
p a3, h3
def a4; t = [(1..3).to_a, (1..3).to_a]; t[0] << :q; t; end
def h4; t = { k: (1..3).to_a }; t[:k].push(:q); t; end
p a4, h4
def a5; t = ["a b".split, "a b".split]; t[0] << :q; t; end
def h5; t = { k: "a b".split }; t[:k].push(:q); t; end
p a5, h5
def a6; t = [[3, 1].sort, [3, 1].sort]; t[0] << :q; t; end
def h6; t = { k: [3, 1].sort }; t[:k].push(:q); t; end
p a6, h6
def a7; t = [[3, 1] + [2], [3, 1] + [2]]; t[0] << :q; t; end
def h7; t = { k: [3, 1] + [2] }; t[:k].push(:q); t; end
p a7, h7
def a8; t = [{ a: 1 }.values, { a: 1 }.values]; t[0] << :q; t; end
def h8; t = { k: { a: 1 }.values }; t[:k].push(:q); t; end
p a8, h8
def a9; t = ["ab".chars, "ab".chars]; t[0] << :q; t; end
def h9; t = { k: "ab".chars }; t[:k].push(:q); t; end
p a9, h9
def a10; t = [[1, 2, 3].first(2), [1, 2, 3].first(2)]; t[0] << :q; t; end
def h10; t = { k: [1, 2, 3].first(2) }; t[:k].push(:q); t; end
p a10, h10
def a11; t = [[1.5, 2.5].reverse, [1.5, 2.5].reverse]; t[0] << :q; t; end
def h11; t = { k: [1.5, 2.5].reverse }; t[:k].push(:q); t; end
p a11, h11
def a12; t = ["ab".bytes, "ab".bytes]; t[0] << :q; t; end
def h12; t = { k: "ab".bytes }; t[:k].push(:q); t; end
p a12, h12
def a13; t = [[[1, 2]].flatten, [[1, 2]].flatten]; t[0] << :q; t; end
def h13; t = { k: [[1, 2]].flatten }; t[:k].push(:q); t; end
p a13, h13
def each_row; t = ["ab".chars, "c".chars]; t.each { |r| r << 1.5 }; t; end
def index_row(s); t = [s.bytes, s.bytes]; t[1][0] = "x"; t[0].concat([nil, :b]); t; end
def kept(t) = t
def handed; t = ["ab".chars]; kept(t)[0].unshift(1); t << ["z"]; t; end
p each_row, index_row("hi"), handed
