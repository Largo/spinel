# CSV over files and Strings in other encodings: the option and the open mode
# of CSV.read, CSV.foreach and CSV.open, and the encoding of what is written.
require "csv"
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
P = "/tmp/spinel_csv_encodings_#{$$}_p"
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
[P].each { |f| File.delete(f) if File.exist?(f) }
