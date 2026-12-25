# spinel: share
# Two Strings in different encodings: which joins and searches CRuby allows,
# the encoding of the answer, and the words of Encoding::CompatibilityError.
def show(l) = (puts "#{l}: #{begin; yield.inspect; rescue => e; "#{e.class}: #{e.message}"; end}")
l1 = "h\u00e9".encode("ISO-8859-1"); l2 = "\u0142".encode("ISO-8859-2"); sj = "\u65e5".encode("Shift_JIS"); u = "\u00fc"; a = "ab"
all = { "l1" => l1, "l2" => l2, "sj" => sj, "u" => u, "a" => a, "e" => "" }
all.each do |n, x|
  all.each do |m, y|
    show("#{n} concat #{m}") { s = x.dup; s.concat(y, "z"); [s, s.encoding, s.length] }
    show("#{n} concat z #{m}") { s = x.dup; s.concat("z", y); [s, s.encoding, s.length] }
    show("#{n} prepend #{m}") { s = x.dup; s.prepend(y, "z"); [s, s.encoding, s.length] }
    show("#{n} prepend1 #{m}") { s = x.dup; s.prepend(y); [s, s.encoding, s.length] }
    show("#{n} << #{m}") { s = x.dup; s << y; [s, s.encoding, s.length] }
    show("#{n} + #{m}") { s = x + y; [s, s.encoding, s.length] }
    show("#{n} insert #{m}") { s = x.dup; s.insert(-1, y); [s, s.encoding, s.length] }
    show("#{n} []= #{m}") { s = x.dup; s[0, 1] = y; [s, s.encoding, s.length] }
    show("#{n} replace #{m}") { s = x.dup; s.replace(y); [s, s.encoding, s.length] }
    show("#{n} join #{m}") { s = [x, y].join; [s, s.encoding, s.length] }
    show("#{n} join sep #{m}") { s = [x, x].join(y); [s, s.encoding, s.length] }
    show("#{n} center #{m}") { s = x.center(6, y); [s, s.encoding, s.length] } unless m == "e"
    show("#{n} tr #{m}") { s = x.tr("a", y); [s, s.encoding, s.length] }
    show("#{n} delete #{m}") { s = x.delete(y); [s, s.encoding, s.length] }
    show("#{n} index #{m}") { [x.index(y), x.include?(y), x.start_with?(y), x.end_with?(y), x.count(y)] }
    show("#{n} partition #{m}") { x.partition(y).map { |q| [q, q.encoding] } }
    show("#{n} split #{m}") { x.split(y).map { |q| [q, q.encoding] } }
    show("#{n} sub #{m}") { s = x.sub("a", y); [s, s.encoding] }
    show("#{n} format #{m}") { s = format("%s%s", x, y); [s, s.encoding] }
    show("#{n} == #{m}") { [x == y, x.eql?(y), (x <=> y).class, Encoding.compatible?(x, y)] }
  end
end
