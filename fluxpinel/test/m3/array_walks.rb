# The methods of Array and String that walk with a block and that C writes:
# each_index, cycle, uniq, combination, bsearch, bsearch_index, each_byte, each_line.
a = [5, 3, 5, 1]
p a.each_index { |i| p i }, [].each_index { p 1 }
p a.each_index { |i| break i * 2 if i == 2 }
b = [1, 2, 3]
b.each_index { |i| b << 0 if b.size < 5; p i }
b.each_index { |i| b.pop; p i }
p b

n = 0
p [1, 2].cycle(2) { |x| n += x }, n, [1, 2].cycle(0) { p 1 }, [1, 2].cycle(-1) { p 1 }, [].cycle { p 1 }
p [1, 2].cycle { |x| n += x; break n if n > 20 }
c = [1, 2, 3]
c.cycle { |x| c.shift; p x }
p [1].cycle(nil) { |x| break :b }
begin
  [1].cycle("x") { }
rescue TypeError => e
  puts e.message
end

p a.uniq { |x| x % 4 }, a.uniq { |x| nil }, a.uniq { |x| [x] }, [[1, 2], [3, 2]].uniq { |x, y| y }
p a.uniq { |x| break x }, [].uniq { 1 }, (1..6).uniq { |x| x % 3 }, { a: 1, b: 1 }.uniq { |k, v| v }
class Key
  attr_reader :n
  def initialize = @n = 0
  def hash = (@n += 1; 1)
  def eql?(o) = true
end
k = [Key.new, Key.new]
p a.uniq { |x| k[x % 2] }, k.map(&:n)
d = [1, 2, 2, 3]
p d.uniq! { |x| x }, d, d.uniq! { |x| x }

(0..4).each { |i| r = []; p [1, 2, 3].combination(i) { |x| r << x }; p r }
r = []
[1, 2, 3, 4, 5].combination(3) { |x, y, z| r << [x, y, z] }
p r, [1, 2].combination(-1) { p 1 }, [1, 2, 3].combination(2) { |x| break x }
e = [1, 2, 3]
e.combination(2) { |x| e.clear; x << 9; p x }
p e

s = [1, 4, 7, 10, 12]
p s.bsearch { |x| x >= 4 }, s.bsearch { |x| x >= 6 }, s.bsearch { |x| x >= -1 }, s.bsearch { |x| x >= 100 }
p s.bsearch { |x| 1 - x / 4 }, s.bsearch { |x| 4 - x / 2 }, s.bsearch { |x| 0.0 }, s.bsearch { |x| -0.5 }, s.bsearch { |x| nil }
p s.bsearch_index { |x| x >= 7 }, s.bsearch_index { |x| 7 <=> x }, s.bsearch_index { |x| false }, s.bsearch { |x| 0r }
p s.bsearch { |x| 2**70 }, s.bsearch { |x| break :x }, [].bsearch { true }
[-> { "a" }, -> { :a }, -> { Object.new }, -> { [] }].each do |f|
  s.bsearch { f.call }
rescue TypeError => x
  puts x.message
end

p "aé".each_byte { |x| p x }, "".each_byte { p 1 }, "ab".each_byte { |x| break x }
t = +"abc"
t.each_byte { |x| t << "d" if t.size < 5; p x }
p "a\nb\n\nc".each_line { |l| p l }, "".each_line { p 1 }, "\n".each_line { |l| p l }, "x".each_line { |l| break l * 2 }
p "é\nü".each_line.to_a, "a\nb\n".each_line(chomp: true) { |l| p l }, "a,b".each_line(",") { |l| p l }
u = +"a\nb\nc"
u.each_line { |l| u.clear; p l, l.frozen?, l.encoding }
"a\nb".b.each_line { |l| p l.encoding.name }
"\xff\n\xfe".each_line { |l| p l, l.valid_encoding? }
p "a\0\nb".each_line { |l| p l }
"\x82\xa0\na".dup.force_encoding("Shift_JIS").each_line { |l| p l.bytes, l.encoding }

# with a pattern, and grep: a class, a Range, a Regexp, a Proc, an object with its own ===
class Even; def self.===(x) = x.is_a?(Integer) && x.even?; end
class Pat; def ===(x) = x == 3; end
x = [1, 2, 3, "a", nil, 2.5]
[Integer, 1..2, /a/, ->(v) { v == 2 }, Even, Pat.new, nil, "a", NilClass, Comparable].each do |q|
  p [x.any?(q), x.all?(q), x.none?(q), x.one?(q), x.grep(q), x.grep_v(q)], x.grep(q) { |v| [v] }
  p(x.map { |v| v in ^q })
end
p [1, 2].all?(Integer), [1, 2].grep(Integer)
class Integer; def self.===(x) = x == 2; end
p [1, 2].all?(Integer), [1, 2].grep(Integer), (1 in Integer), (2 in Integer)
"b1a2" =~ /b/
p ["a1", "b2"].any?(/\d/), $~, ["a1", "b2"].grep(/b(\d)/) { $1 }, "abab".gsub(/[ab]/, "a" => "1"), "ab".gsub(/a/, { "a" => :x }),
  "ab".gsub(/./, Hash.new { |h, z| z * 2 })
class Hash
  alias old_aref []
  def [](k) = "<#{old_aref(k)}>"
end
p({ "a" => 1 }["a"])

# a wrong count of arguments, which the method itself tells
def count_error
  yield
rescue ArgumentError => e
  puts "#{e.message} in #{e.backtrace[0][/(\w+)'\z/, 1]}"
end
count_error { [1].each_index(5) { } }
count_error { [1].cycle(1, 2) { } }
count_error { [1].uniq(1) { } }
count_error { [1].combination { } }
count_error { [1].combination(1, 2) { } }
count_error { [1].bsearch(1) { } }
count_error { [1].bsearch_index(1) { } }
count_error { "a".each_byte(1) { } }
begin
  [1].bsearch { Float::NAN }
rescue ArgumentError => e
  puts e.message
end
