# CSV over files and Strings in other encodings: the option and the open mode
# of CSV.read, CSV.foreach and CSV.open, and the encoding of what is written.
require "csv"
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
P = File.join(Dir.tmpdir, "spinel_csv_encodings_#{$$}")
File.binwrite(P, "Name;Ort\nM\xFCller;Z\xFCrich\n\"a;\xE9\";b\n".b)
show("read") { encs(CSV.read(P, encoding: "ISO-8859-1", col_sep: ";")) }
show("read conv") { encs(CSV.read(P, encoding: "ISO-8859-1:UTF-8", col_sep: ";")) }
show("read ext") { encs(CSV.read(P, external_encoding: "ISO-8859-1", internal_encoding: "UTF-8", col_sep: ";")) }
show("foreach mode") { a = []; CSV.foreach(P, "r:ISO-8859-1:UTF-8", col_sep: ";") { |r| a << r }; encs(a) }
show("foreach enc") { a = []; CSV.foreach(P, encoding: "ISO-8859-1:UTF-8", col_sep: ";") { |r| a << r }; encs(a) }
show("foreach headers") { a = []; CSV.foreach(P, encoding: "ISO-8859-1:UTF-8", col_sep: ";", headers: true) { |r| a << r["Ort"] }; a }
show("open rb") { CSV.open(P, "rb:ISO-8859-1", col_sep: ";") { |c| [c.encoding, encs(c.read)] } }
show("open rb conv") { CSV.open(P, "rb:ISO-8859-1:UTF-8", col_sep: ";") { |c| [c.encoding, encs(c.read)] } }
show("open opts") { CSV.open(P, "rb", encoding: "ISO-8859-1", col_sep: ";") { |c| [c.encoding, encs(c.read)] } }
show("open undef") { CSV.open(P, "w", encoding: "ISO-8859-1", undef: :replace, col_sep: ";") { |c| c << ["é", "€", "x"] }; File.binread(P) }
show("open undef write utf8") { CSV.open(P, "w:ISO-8859-1") { |c| c << ["é", "ü;,", nil] }; File.binread(P) }
show("open sjis") { CSV.open(P, "w:Shift_JIS") { |c| c << ["日本", "表,"] }; File.binread(P) }
show("read sjis") { encs(CSV.read(P, encoding: "Shift_JIS:UTF-8")) }
show("read sjis raw") { encs(CSV.read(P, encoding: "Shift_JIS")) }
show("parse sjis") { encs(CSV.parse("日本,\"表,\"\n".encode("Shift_JIS"))) }
show("parse_line") { encs([CSV.parse_line("\xE9,b".dup.force_encoding("ISO-8859-1"))]) }
show("generate") { CSV.generate(encoding: "ISO-8859-1") { |c| c << ["é".encode("ISO-8859-1"), "b"] } }
show("generate str") { CSV.generate((+"").force_encoding("ISO-8859-1"), col_sep: ";", encoding: Encoding.find("ISO-8859-1")) { |c| c << ["a;é".encode("ISO-8859-1"), 1]; c << [c.encoding.name, "ü".encode("ISO-8859-1")] } }
show("generate_line") { CSV.generate_line(["é".encode("ISO-8859-1"), "b"]) }
show("generate_line utf8") { CSV.generate_line(["é", "b"]) }
show("generate enc asc") { CSV.generate(encoding: "ISO-8859-1") { |c| c << ["e", "b"] } }
show("to_csv") { ["é".encode("ISO-8859-1"), "b\n"].to_csv }
show("unknown") { CSV.open(P, "r", bogus: 1) { |c| c.read } }
show("invalid") { File.binwrite(P, "a,\xE9\n"); CSV.read(P) }
show("bom") { File.binwrite(P, "\xEF\xBB\xBFa,b\n"); [CSV.read(P), CSV.read(P, encoding: "BOM|UTF-8"), CSV.open(P, "r:BOM|UTF-8") { |c| c.read }] }
show("lineno") { File.binwrite(P, "a,\xE9\nb,c\n"); CSV.open(P, "r:ISO-8859-1:UTF-8") { |c| c.shift; [c.lineno, c.line, c.shift, c.shift] } }
# what is written is converted to the encoding the caller gave
L1 = "ISO-8859-1"
show("generate conv") { CSV.generate(encoding: L1) { |c| c << ["é", "ü;,", nil] } }
show("generate undef") { CSV.generate(encoding: L1) { |c| c << ["€", "b"] } }
show("generate mixed") { CSV.generate(encoding: L1) { |c| c << ["é", "ü".encode(L1)] } }
show("generate into l1") { CSV.generate(String.new("x\n", encoding: L1)) { |c| c << ["é", "b"]; c << ["a", nil] } }
show("generate into utf8") { CSV.generate(+"x\n") { |c| c << ["é".encode(L1), "b"] } }
show("generate binary") { CSV.generate(encoding: "BINARY") { |c| c << ["é", "b"] } }
show("generate bytes") { CSV.generate(encoding: L1) { |c| c << ["é".b, "b"] } }
show("generate dflt") { CSV.generate { |c| c << ["a"]; c << ["é".encode(L1), "b"] } }
show("generate dflt mixed") { CSV.generate { |c| c << ["é".encode(L1)]; c << ["ü"] } }
show("generate headers") { CSV.generate(encoding: L1, headers: ["é", "x"], write_headers: true) { |c| c << ["ü", "b"] } }
show("generate_line conv") { CSV.generate_line(["é", "b"], encoding: L1) }
show("generate_line undef") { CSV.generate_line(["€", "b"], encoding: L1) }
show("generate_line sjis") { CSV.generate_line(["a,", "表\""], encoding: "Shift_JIS") }
show("generate_line utf16") { CSV.generate_line(["é".encode("UTF-16LE"), "b".encode("UTF-16LE")]) }
show("generate utf16") { u = "UTF-16LE"; CSV.generate(String.new(encoding: u), col_sep: ";".encode(u), row_sep: "\n".encode(u), quote_char: "\"".encode(u)) { |c| c << ["é".encode(u), "b;".encode(u)] } }
show("generate_lines conv") { CSV.generate_lines([["ä", 1], ["b", 2]], encoding: L1) }
show("table to_csv") { CSV.parse("ä,b\nö,2\n", headers: true).to_csv(encoding: L1) }
show("array to_csv") { ["ä", 1].to_csv(encoding: L1) }
show("new into l1") { s = String.new(encoding: L1); CSV.new(s) << ["é"]; s }
# a file that converts is read in parts
show("long") do
  File.binwrite(P, "M\xFCller;Z\xFCrich\n\"a;\n\xE9\";b\r\n".b * 6000)
  n = 0
  bad = 0
  CSV.foreach(P, encoding: "ISO-8859-1:UTF-8", col_sep: ";") do |r|
    bad += 1 if r != (n.even? ? ["Müller", "Zürich"] : ["a;\né", "b"])
    n += 1
  end
  [n, bad, CSV.open(P, "r:ISO-8859-1:UTF-8", col_sep: ";") { |c| c.shift; c.shift }]
end
show("encodings") { [CSV.generate_line(["a", "b"]), ["a"].to_csv, CSV.generate_line(["\xff".b, "b"]), CSV.generate_line(["é", "b"], encoding: "US-ASCII")].map { |s| s.encoding.to_s } }
[P].each { |f| File.delete(f) if File.exist?(f) }
