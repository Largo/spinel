# Constant tables whose value is known when the program is compiled are in
# the program as data (docs/internals/baked-tables.md). They stay ordinary
# Arrays: every way of changing one must work as it does on an Array built
# at run time, with the collector running at any point of it.
# spinel: gc-minor
# spinel: gc-stress
# spinel: decisions

INTS = [3, 1, 4, 1, 5, 9, 2, 6]
FLOATS = [1.5, -0.0, 2.25, 1e300]
ROWS = [[1, 2, 3], [4, 5, 6], [7, 8, 9]]
FROWS = [[0.5, 1.5], [2.5, 3.5]]
SQUARES = (0...10).map { |i| i * i }
GRID = (0...4).map { |y| (0...5).map { |x| y * 10 + x } }
MIXED = [1, nil, 2.5, true, false, [7, 8], [1.5], [nil, 1]]
CUBE = (0..2).map { |a| (0..2).map { |b| (0..2).map { |c| a * 9 + b * 3 + c } } }
LUT = [0, 4, 8, 12].map do |attr|
  (0..7).map do |j|
    (0...16).map do |i|
      clr = i[3 - j % 4] * 2 + i[j % 4]
      clr != 0 ? attr | clr : 0
    end
  end.transpose
end
FROZEN = [1, 2, 3].freeze
DEEP_FROZEN = [[1, 2].freeze, [3, 4].freeze].freeze
EMPTY = []
EMPTY_ROWS = [[], [1], []]
FILLED = Array.new(6, 7)
BLOCKED = Array.new(5) { |i| i * 2 + 1 }
SHARED = Array.new(3, [0, 0])
WIDTH = 6
SCALED = (0...WIDTH).map { |i| i * WIDTH }
BUFFER = Array.new(16, 0)

# reads
p INTS, FLOATS, ROWS, FROWS, SQUARES, GRID, MIXED
p CUBE[2][1][0], CUBE.flatten.sum, LUT[3][15], LUT.size, LUT[0].size, LUT[1][9].sum
p FROZEN.frozen?, DEEP_FROZEN.frozen?, DEEP_FROZEN[0].frozen?, INTS.frozen?, ROWS[0].frozen?
p EMPTY, EMPTY.size, EMPTY_ROWS, FILLED, BLOCKED, SCALED

# stores in place
INTS[0] = 30
ROWS[1][1] = 50
FLOATS[1] = 9.5
GRID[3][4] = -1
CUBE[0][0][0] = 99
LUT[2][3][1] = 77
p INTS, ROWS, FLOATS, GRID[3], CUBE[0][0], LUT[2][3]

# growth: the first push moves the elements out of the program's data
INTS << 7
INTS.push(8, 9)
20.times { |i| INTS << i }
p INTS.size, INTS.last, INTS[8], INTS.sum
FLOATS << 0.25
p FLOATS
ROWS[0] << 10
ROWS << [11, 12]
p ROWS
EMPTY << 1
EMPTY << 2
p EMPTY
EMPTY_ROWS[0] << 5
EMPTY_ROWS[2].push(6, 7)
p EMPTY_ROWS
BUFFER[40] = 3
p BUFFER.size, BUFFER[40], BUFFER[39].inspect

# shrinking and moving
p SQUARES.pop, SQUARES.shift, SQUARES
SQUARES.unshift(-1, -2)
p SQUARES
SQUARES.insert(2, 100)
p SQUARES
SQUARES.delete_at(0)
SQUARES.delete(49)
p SQUARES
SQUARES.concat([5, 6, 7, 8, 9, 10, 11, 12])
p SQUARES
SQUARES.clear
p SQUARES, SQUARES.empty?
SQUARES << 4
p SQUARES

# rotate!, sort!, reverse!, uniq!, map!, fill, replace
BLOCKED.rotate!(2)
p BLOCKED
BLOCKED.rotate!(-1)
p BLOCKED
FILLED.fill(2, 1, 3)
p FILLED
GRID[0].reverse!
GRID[1].sort! { |a, b| b <=> a }
GRID[2].map! { |x| x + 1 }
p GRID
w = [5, 5, 6, 6, 7]
SCALED.replace(w)
SCALED.uniq!
p SCALED
SCALED.replace((0...40).to_a)
p SCALED.size, SCALED[39]

# a store of another kind of value through a row: the row becomes a general Array
row = MIXED[5]
row << "str"
p row, MIXED[5]
frow = FROWS[1]
FROWS[0][0] = 1
p FROWS
lrow = LUT[1][9]
lrow[0] = "tile"
lrow << :sym
p lrow, LUT[1][9], LUT[1][8]
crow = CUBE[1][1]
crow[1] = nil
p crow, CUBE[1][1]
GC.start
junk = (0...2000).map { |i| [i, i.to_s] }
GC.start
p row, lrow, crow, junk.size, MIXED[5], LUT[1][9]

# nil into an Integer array
FILLED[1] = nil
p FILLED, FILLED.compact

# shared rows stay shared
SHARED[0][1] = 5
p SHARED, SHARED[0].equal?(SHARED[2])

# frozen tables refuse
begin
  FROZEN << 4
rescue => e
  p e.class
end
begin
  DEEP_FROZEN[1][0] = 9
rescue => e
  p e.class
end
begin
  DEEP_FROZEN << [5]
rescue => e
  p e.class
end
p FROZEN, DEEP_FROZEN

# copies are heap Arrays of their own
d = INTS.dup
d << 1000
p d.size == INTS.size + 1, ROWS.map(&:dup).flatten.size
f = FROZEN.dup
f << 4
p f, FROZEN
p GRID.transpose[0], (INTS + [1]).size, ROWS.flatten.size, FLOATS.sort.first, INTS.frozen?
ROWS.freeze
p ROWS.frozen?
begin
  ROWS << [1]
rescue => e
  p e.class
end
INTS.freeze
begin
  INTS[0] = 1
rescue => e
  p e.class
end
p INTS.hash == INTS.dup.hash, ROWS == ROWS.map(&:dup), INTS.eql?(INTS.dup)

# an Integer pushed into Float rows through a block parameter: such rows are
# general Arrays in the program, and stay so
FMIX = [[0.5, 1.5], [2.5]]
FMIX.each { |r| r << 3 }
p FMIX
IMIX = (0..2).map { |i| [i, i + 1] }
IMIX.each { |r| r.unshift(0.25) }
p IMIX

# a table in a class body, and one made from Integer constants
class Palette
  SHIFT = 3
  RAMP = (0...8).map { |i| (i << SHIFT) | (i >> 1) }
  PAIRS = RAMP.size.times.map { |i| [i, i * i] }
  def self.at(i) = RAMP[i]
end
p Palette::RAMP, Palette.at(5), Palette::PAIRS
Palette::RAMP[5] = -1
p Palette.at(5)

# nothing of a table's size: an empty Array many times over, and Arrays an
# expression makes and drops
NONE = [[1, 2], [] * 1_000_000_000_000]
DROPPED = (0...4).map { |i| 200.times { [] }; i }
p NONE, DROPPED
