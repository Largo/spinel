# #size and #length of a String a boxed value holds, 7-bit or not, and the
# values of other classes beside it
vals = ["abc", "héllo", "", :sym, [1, 2], { a: 1 }, "日本語".b, +"x" * 3]
vals.each { |v| p v.size, v.length }
recs = [{ name: "né", n: 1 }, { name: "abc", n: 2 }]
p recs.sum { |r| r[:name].size + r[:n] }
p recs.map { |r| r[:missing] }, recs[0][:name]

# appends that take a buffer from 7-bit to not and back, with its length
# read in between
b = +""
b << "abc"; p b.size
b << "é"; p b.size, b.bytesize
b << "def"; p b.size, b.length
b.replace("xyz"); p b.size
b << "日本"; p b.size, b.bytesize
b.clear; b << "q"; p b.size, b
c = +"日本語"
p c.size
c << "!"; p c.size
c << "語"; p c.size, c.bytesize, c
