# String#to_i on a String read through a boxed value reads it as String#to_i
# does: `_` between digits is a separator, so "1_000" is 1000, not 1.
vals = ["1_000", 7, nil, " -2_5x", "0x1f", "12__3", "_9", 2.7]
vals.each { |v| p v.to_i }
p vals[0].to_s.to_i
