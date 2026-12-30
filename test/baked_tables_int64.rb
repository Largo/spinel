# A baked table's Integers are whole 64-bit words in the program's data
# (docs/internals/baked-tables.md): values past 32 bits, the smallest and the
# largest Integer, and a table computed from shifts.
# spinel: int64
# spinel: gc-stress
WIDE = [1 << 40, -(1 << 62), 9223372036854775807, -9223372036854775807 - 1, 4294967296, -1, 2147483648, -2147483649]
MASKS = (0...63).map { |i| 1 << i }
PAIRS = (30..34).map { |i| [(1 << i) - 1, -(1 << i)] }
HALVES = [0.5, -1.0e300, 1.0e-300, 4503599627370496.5, -0.0]
p WIDE, MASKS.size, MASKS[62], MASKS[32], MASKS.sum, PAIRS, HALVES
WIDE << 1
WIDE[0] += 1
MASKS.rotate!(1)
PAIRS[4] << (1 << 50)
p WIDE, MASKS[0], MASKS[62], PAIRS[4], WIDE.min, WIDE.max
