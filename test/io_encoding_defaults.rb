# Encoding.default_external and Encoding.default_internal name the
# encodings of a file opened without one.
def show(label)
  v = yield
  puts "#{label}: #{v.inspect}#{v.is_a?(String) ? " " + v.encoding.to_s : ""}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end
$VERBOSE = nil
require "tmpdir"
P = "#{Dir.tmpdir}/spinel_io_encoding_defaults_#{$$}_p"
Q = "#{Dir.tmpdir}/spinel_io_encoding_defaults_#{$$}_q"
File.binwrite(P, "caf\xE9;na\xEFve\n1;2\n")
Encoding.default_external = "ISO-8859-1"
show("ext read") { [File.read(P).b, File.read(P).encoding] }
show("ext open") { File.open(P) { |f| [f.gets.b, f.external_encoding, f.internal_encoding, f.getc.encoding] } }
show("ext readlines") { File.readlines(P).map { |l| [l.b, l.encoding] } }
show("ext foreach") { File.foreach(P).map { |l| [l.b, l.encoding] } }
show("ext rb") { File.open(P, "rb") { |f| [f.gets.encoding, f.external_encoding] } }
show("ext w") { File.open(Q, "w") { |f| f.write("\u00e9"); f.external_encoding } }
show("ext w raw") { File.binread(Q) }
show("ext write") { File.write(Q, "\u00e9"); File.binread(Q) }
show("ext explicit") { File.open(P, "r:UTF-8") { |f| [f.gets, f.external_encoding] } }
show("ext popen") { IO.popen(["cat", P]) { |f| [f.gets.encoding, f.external_encoding] } }
show("ext backtick") { `cat #{P}`.encoding }
show("ext pipe") { r, w = IO.pipe; w << "caf\xE9\n".b; w.close; x = [r.gets.encoding, r.external_encoding]; r.close; x }
Encoding.default_internal = "UTF-8"
show("int read") { File.read(P) }
show("int open") { File.open(P) { |f| [f.gets, f.external_encoding, f.internal_encoding] } }
show("int readlines") { File.readlines(P) }
show("int foreach") { File.foreach(P).to_a }
show("int rb") { File.open(P, "rb") { |f| [f.gets, f.external_encoding, f.internal_encoding] } }
show("int w") { File.open(Q, "w") { |f| f.write("\u00e9"); [f.external_encoding, f.internal_encoding] } }
show("int w raw") { File.binread(Q) }
show("int r ext") { File.open(P, "r:ISO-8859-15") { |f| [f.gets, f.external_encoding, f.internal_encoding] } }
show("int r utf8") { File.open(P, "r:UTF-8") { |f| [f.gets, f.external_encoding, f.internal_encoding] } }
show("int w ext") { File.open(Q, "w:ISO-8859-15") { |f| f.write("\u20ac"); [f.external_encoding, f.internal_encoding] } }
show("int w ext raw") { File.binread(Q) }
show("int kw") { File.read(P, encoding: "ISO-8859-15") }
show("int kw ext") { File.read(P, external_encoding: "ISO-8859-15") }
show("int bin") { File.read(P, encoding: "BINARY") }
show("int binread") { File.binread(P) }
show("int dash") { File.open(P, "r:ISO-8859-1:-") { |f| [f.gets, f.external_encoding, f.internal_encoding] } }
show("int set") { File.open(P, "rb") { |f| f.set_encoding("ISO-8859-1"); [f.gets, f.external_encoding, f.internal_encoding] } }
show("int set nil") { File.open(P, "rb") { |f| f.set_encoding(nil); [f.gets, f.external_encoding, f.internal_encoding] } }
show("int set nil2") { File.open(P, "rb") { |f| f.set_encoding(nil, nil); [f.gets, f.external_encoding, f.internal_encoding] } }
Encoding.default_external = "UTF-8"
Encoding.default_internal = nil
show("back") { File.open(P) { |f| [f.external_encoding, f.internal_encoding, f.gets.encoding] } }
[P, Q].each { |f| File.delete(f) if File.exist?(f) }
