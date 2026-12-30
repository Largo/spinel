# A table stays the code that builds it where the compiler cannot know its
# value, or where the program's own code takes part in making it.
# absent: SP_STATIC_TAB_MAKE
class Integer
  def succ = self + 100
end
class Array
  def reverse = [42]
end
def twice(x) = x * 2
$base = 5
SEED = ARGV.size
# Integer#succ is the program's
A = (0..3).map { |i| i.succ }
# Array#reverse is the program's
R = [1, 2, 3].reverse
# a method of the program, a global variable, a constant that is no literal
B = (0..3).map { |i| twice(i) }
C = (0..3).map { |i| i + $base }
D = (0..3).map { |i| i + SEED }
# an element that raises as it is computed
E = [1, 2, 3].map { |i| 6 / (i - 2) } rescue [0]
# the C library's arithmetic
G = (0..2).map { |i| Math.sqrt(i * 4.0) }
# other kinds of value
I = [["a", 1], ["b", 2]]
J = [:x, nil, true]
# assigned under a condition, and the value of a call
if ARGV.empty?
  L = [1, 2, 3]
end
def make = [4, 5, 6]
M = make
# a table of the code around it
n = 3
N = (0...n).map { |i| i * n }
# general Arrays above all: they are built on the heap either way
O = [[1, 2, 3], (0...400).map { |i| [i, i.even?] }]
p A, R, B, C, D, E, G, I, J, L, M, N, O[1].size, O[1][5]
