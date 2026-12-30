# A fold without a seed starts with the first row; a block that answers another
# kind of Array than the rows are gives the accumulator that kind, by its last
# value and by `next`.
def pairs; r = [[1, 2], [3], [4]]; r.inject { |a, b| [a, b] }; end
def floats; r = [[1.5, 2.5], [3.5]]; r.reduce { |a, b| [a, b] }; end
def mixed; r = [[1, 2], [3], [4]]; r.inject { |a, b| [a, 5] }; end
def strings; r = [[1, 2], [3], [4]]; r.inject { |a, b| a.map(&:to_s) }; end
def branch; r = [[1, 2], [3], [4]]; r.inject { |a, b| [a, b] if a.size > 1 }; end
def by_next; r = [[1, 2], [3], [4]]; r.inject { |a, b| next [a, b] if b[0] == 3; a }; end
def seeded_next; r = [[1, 2], [3], [4]]; r.inject([9]) { |a, b| next [a, b] if b[0] == 3; a }; end
def next_nil; r = [[1, 2], [3], [4]]; r.inject { |a, b| next if b[0] == 3; b }; end
def next_number; r = [[1, 2], [3], [4]]; r.inject { |a, b| next 5 if b[0] == 4; b }; end
def one_row; r = [[1, 2]]; x = r.inject { |a, b| [a, b] }; x << 3; [x, r]; end
def same_kind; r = [[1, 2], [3], [4]]; x = r.inject { |a, b| a + b }; x.sum; end
def pushed; r = [[1, 2], [3], [4]]; x = r.inject { |a, b| a << b.size }; [x, r]; end
def hash_next; [1, 2, 3].inject({ 1 => 2 }) { |a, b| next a.merge({ "s" => 1 }) if b == 2; a.merge({ b => b }) }; end
p pairs, floats, mixed, strings, branch, by_next, seeded_next, next_nil, next_number
p one_row, same_kind, pushed, hash_next
r = [[1, 2], [3], [4]]
p r.inject { |a, b| [a, b] }
