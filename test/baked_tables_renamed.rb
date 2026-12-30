# A program that changes a core method under its second name alone: a table
# computed with that name is computed by the program's method.
class Array
  def length; 42; end
  def collect; [43]; end
  def reduce; 44; end
  def filter; [45]; end
  def collect_concat; [46, 46]; end
end
class Range
  def entries; [47]; end
  def collect; [48]; end
end
class Float
  def magnitude; 49.0; end
  def to_int; 50; end
end
class Integer
  define_method(:next) { 51 }
end
LENGTHS = [1, 2].map { |x| [x].length }
COLLECTED = [1, 2].collect { |x| x }
REDUCED = [1, 2].map { |x| [x, 1].reduce { |a, b| a + b } }
FILTERED = [1, 2].filter { |x| x > 1 }
CONCAT = [1, 2].map { |x| [1, 2].collect_concat { |y| [y, y] }.size }
ENTRIES = (1..3).entries
RANGE = (1..2).collect { |x| x }
MAGNITUDES = [1.5, -2.5].map { |x| x.magnitude }
INTS = [1.5, -2.5].map { |x| x.to_int }
NEXTS = [1, 2].map { |x| x.next }
p LENGTHS, COLLECTED, REDUCED, FILTERED, CONCAT, ENTRIES, RANGE, MAGNITUDES, INTS, NEXTS
# the first names are the core's still
SIZES = [1, 2].map { |x| [x].size }
SUCCS = [1, 2].map { |x| x.succ }
p SIZES, SUCCS
