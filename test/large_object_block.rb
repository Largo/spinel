# Objects of 32 KB and more: a String read or made whole, whose bytes lie in
# the object itself, and objects that hold large blocks. On macOS each such
# block is a mapping of its own (lib/sp_gc.h), begun at a page, and what the
# collector keeps in front of an object has to have its place in it.
require "tmpdir"

path = File.join(Dir.tmpdir, "spinel_large_object_#{Process.pid}")
File.write(path, "0123456789abcdef" * 20_000)
s = File.read(path)
puts s.bytesize, s[-16..], s.hash == ("0123456789abcdef" * 20_000).hash
puts File.binread(path).encoding
puts File.readlines(path).size
File.unlink(path)

# every size on both sides of the bound, and of a page
sizes = [32_700, 32_719, 32_720, 32_735, 32_736, 32_752, 32_767, 32_768, 32_784, 49_152, 65_535, 65_536, 131_072, 1_000_000]
kept = sizes.map { |n| ("x" * n).upcase }
puts kept.map(&:bytesize) == sizes
puts kept.all? { |k| k.count("X") == k.bytesize }

# made and dropped, over full collections, the kept ones still whole
sum = 0
200.times do |i|
  t = ("%06d" % i) * 7_000
  sum += t.reverse.bytesize
  kept[i % kept.size] = t if i % 20 == 0
  GC.start if i % 50 == 49
end
GC.start
puts sum
puts kept.map { |k| k[0, 6] }.join(" ")

# large blocks of other objects, resized
a = Array.new(9_000) { |i| i.to_s }
h = {}
9_000.times { |i| h[i.to_s] = i }
f = Array.new(9_000) { |i| i * 0.5 }
GC.start
a.concat(a)
f.concat(f)
9_000.times { |i| h["b#{i}"] = i }
GC.start
puts a.size, a[17_999], h.size, h["b8999"], h["8999"], f.sum
a.shift(17_000)
h.delete_if { |k, _| k.start_with?("b") }
GC.start
puts a.size, h.size, a.last, h.keys.last

# frozen Strings, and one that grows after a collection saw it
fr = ("q" * 40_000).freeze
g = +("p" * 40_000)
GC.start
g << "r" * 40_000
g << fr
GC.start
puts g.bytesize, g[39_999, 2], g[79_999, 2], fr.frozen?
