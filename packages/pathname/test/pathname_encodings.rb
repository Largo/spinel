# Pathname#read, #write, #readlines, #each_line and #open in other encodings.
require "pathname"
require "tmpdir"
def show(l)
  r = begin
    v = yield
    v.is_a?(String) ? [v.encoding.to_s, v.b, v.valid_encoding?] : v
  rescue Exception => e
    [e.class, e.message.lines.first.chomp]
  end
  puts "#{l}: #{r.inspect}"
end
def encs(rows) = rows.map { |r| r.map { |f| f && [f.encoding.to_s, f.b] } }
P = File.join(Dir.tmpdir, "spinel_pathname_encodings_#{$$}")
File.binwrite(P, "Name;Ort\nM\xFCller;Z\xFCrich\n\"a;\xE9\";b\n".b)

pn = Pathname.new(P)
show("pn write") { [pn.write("é\nü\n", encoding: "ISO-8859-1"), pn.binread] }
show("pn read") { pn.read(encoding: "ISO-8859-1") }
show("pn read conv") { pn.read(encoding: "ISO-8859-1:UTF-8") }
show("pn read mode") { pn.read(mode: "r:ISO-8859-1:UTF-8") }
show("pn read len") { pn.read(3, 1, encoding: "ISO-8859-1") }
show("pn readlines") { encs([pn.readlines(encoding: "ISO-8859-1:UTF-8")]) }
show("pn readlines chomp") { encs([pn.readlines(chomp: true, encoding: "ISO-8859-1:UTF-8")]) }
show("pn each_line") { a = []; pn.each_line(encoding: "ISO-8859-1:UTF-8") { |l| a << l }; encs([a]) }
show("pn each_line sep") { a = []; pn.each_line("\n", 2, chomp: true, encoding: "ISO-8859-1:UTF-8") { |l| a << l }; encs([a]) }
show("pn each_line enum") { e = pn.each_line(encoding: "ISO-8859-1:UTF-8"); [e.class, e.size, encs([[e.next], e.to_a])] }
show("pn each_line lazy") { Pathname.new(P + "-none").each_line(encoding: "ISO-8859-1:UTF-8").class }
show("pn open") { pn.open("r:ISO-8859-1:UTF-8") { |f| f.read } }
show("pn open enc") { pn.open(encoding: "ISO-8859-1:UTF-8") { |f| [f.external_encoding, f.internal_encoding, f.read] } }
show("pn open mode enc") { pn.open("rb", encoding: "ISO-8859-1") { |f| [f.external_encoding, f.internal_encoding, f.gets] } }
show("pn write undef") { [pn.write("€", mode: "w:ISO-8859-1", undef: :replace), pn.binread] }
show("pn write bad") { pn.write("€", encoding: "ISO-8859-1") }
show("pn unknown") { pn.write("x"); pn.read(encoding: "no-such") }
[P].each { |f| File.delete(f) if File.exist?(f) }
