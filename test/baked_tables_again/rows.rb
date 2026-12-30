# Loaded by test/baked_tables_again.rb: raises until $ready.
FLAT = [10, 20, 30]
FLAT[0] += 1
GROWN = [1.5, 2.5]
GROWN << 3.5
ROWS = (1..4).map { |i| [i, i * i] }
ROWS[1] << 5
$seen << FLAT << GROWN << ROWS
class Rows
  SHIFTS = (0...4).map { |i| 1 << i }
  SHIFTS.shift
end
raise "not ready" unless $ready
$loaded = true
