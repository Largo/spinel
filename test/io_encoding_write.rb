# Writing a file in another encoding, and the options of File.open,
# File.read, File.readlines and File.write that ask for a conversion.
def show(label)
  v = yield
  puts "#{label}: #{v.inspect}#{v.is_a?(String) ? " " + v.encoding.to_s : ""}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end
require "tmpdir"
P = "#{Dir.tmpdir}/spinel_io_encoding_write_#{$$}_p"
Q = "#{Dir.tmpdir}/spinel_io_encoding_write_#{$$}_q"
def w(label, *a, **k)
  show(label) { File.open(Q, *a, **k) { |f| yield f }; File.binread(Q) }
  show(label + " partial") { File.binread(Q) } if $!
end
show("write") { File.open(Q, "w:ISO-8859-1") { |f| f.write("caf\u00e9") }; File.binread(Q) }
show("write raw") { File.binread(Q) }
show("write ret") { File.open(Q, "w:ISO-8859-1") { |f| [f.write("caf\u00e9"), f.write("a", "\u00e9"), f.print("x"), f.puts("\u00e9"), (f << "\u00e9").class, f.putc("\u00e9"), f.printf("%s", "\u00e9")] } }
show("write all") { File.binread(Q) }
show("syswrite") { File.open(Q, "w:ISO-8859-1") { |f| f.syswrite("caf\u00e9") } }
show("syswrite raw") { File.binread(Q) }
show("write_nonblock") { File.open(Q, "w:ISO-8859-1") { |f| f.write_nonblock("caf\u00e9") } }
show("write_nonblock raw") { File.binread(Q) }
show("pwrite") { File.open(Q, "w:ISO-8859-1") { |f| f.pwrite("caf\u00e9", 0) } }
show("pwrite raw") { File.binread(Q) }
show("undef") { File.open(Q, "w:ISO-8859-1") { |f| f.write("a\u3042") }; File.binread(Q) }
show("undef raw") { File.binread(Q) }
show("undef puts") { File.open(Q, "w:ISO-8859-1") { |f| f.puts("b"); f.puts("a\u3042") }; File.binread(Q) }
show("undef puts raw") { File.binread(Q) }
show("undef raw") { File.binread(Q) }
show("binary") { File.open(Q, "w:ISO-8859-1") { |f| f.write("a\xE9".b) }; File.binread(Q) }
show("binary raw") { File.binread(Q) }
show("binary ascii") { File.open(Q, "w:ISO-8859-1") { |f| f.write("a".b) }; File.binread(Q) }
show("binary ascii raw") { File.binread(Q) }
show("invalid") { File.open(Q, "w:ISO-8859-1") { |f| f.write("a\xE9") }; File.binread(Q) }
show("invalid raw") { File.binread(Q) }
show("foreign") { File.open(Q, "w:ISO-8859-1") { |f| f.write("\u3042\u00e9".encode("UTF-16LE")[1]) }; File.binread(Q) }
show("foreign raw") { File.binread(Q) }
show("same") { File.open(Q, "w:ISO-8859-1") { |f| f.write("\u00e9".encode("ISO-8859-1")) }; File.binread(Q) }
show("same raw") { File.binread(Q) }
show("utf8 foreign") { File.open(Q, "w:UTF-8") { |f| f.write("\u00e9".encode("ISO-8859-1")) }; File.binread(Q) }
show("utf8 foreign raw") { File.binread(Q) }
show("utf8 binary") { File.open(Q, "w:UTF-8") { |f| f.write("\xE9".b) }; File.binread(Q) }
show("utf8 binary raw") { File.binread(Q) }
show("none foreign") { File.open(Q, "w") { |f| f.write("\u00e9".encode("ISO-8859-1")) }; File.binread(Q) }
show("none foreign raw") { File.binread(Q) }
show("b foreign") { File.open(Q, "wb") { |f| f.write("\u00e9".encode("ISO-8859-1")) }; File.binread(Q) }
show("b foreign raw") { File.binread(Q) }
show("w int") { File.open(Q, "w:ISO-8859-1:UTF-8") { |f| f.write("\u00e9") }; File.binread(Q) }
show("w int raw") { File.binread(Q) }
show("utf16le") { File.open(Q, "wb:UTF-16LE") { |f| f.puts("a\u00e9"); f.write("b") }; File.binread(Q) }
show("utf16le raw") { File.binread(Q) }
show("utf16le text") { File.open(Q, "w:UTF-16LE") { |f| f.puts("a\u00e9"); f.write("b") }; File.binread(Q) }
show("utf16le text raw") { File.binread(Q) }
show("utf16") { File.open(Q, "wb:UTF-16") { |f| f.puts("a\u00e9"); f.write("b") }; File.binread(Q) }
show("utf16 raw") { File.binread(Q) }
show("utf16 empty") { File.open(Q, "wb:UTF-16") { |f| }; File.binread(Q) }
show("utf16 empty raw") { File.binread(Q) }
show("iso2022") { File.open(Q, "w:ISO-2022-JP") { |f| f.write("a\u65e5"); f.write("\u672c"); f.puts; f.write("\u65e5") }; File.binread(Q) }
show("iso2022 raw") { File.binread(Q) }
show("iso2022 flush") { File.open(Q, "w:ISO-2022-JP") { |f| f.write("a\u65e5"); f.flush; $sz = File.size(Q); f.write("\u672c") }; File.binread(Q) }
show("iso2022 flush raw") { File.binread(Q) }
p $sz
show("dummy") { File.open(Q, "w:UTF-7") { |f| f.write("a\u00e9") }; File.binread(Q) }
show("dummy raw") { File.binread(Q) }
show("noconv") { File.open(Q, "w:Emacs-Mule") { |f| f.write("a\u00e9") }; File.binread(Q) }
show("noconv raw") { File.binread(Q) }
show("noconv ascii") { File.open(Q, "w:Emacs-Mule") { |f| f.write("a") }; File.binread(Q) }
show("noconv ascii raw") { File.binread(Q) }
show("kw enc") { File.open(Q, "w", encoding: "ISO-8859-1") { |f| f.write("\u00e9") }; File.binread(Q) }
show("kw enc raw") { File.binread(Q) }
show("kw ext") { File.open(Q, "w", external_encoding: "ISO-8859-1") { |f| f.write("\u00e9") }; File.binread(Q) }
show("kw ext raw") { File.binread(Q) }
show("kw ext const") { File.open(Q, "w", external_encoding: Encoding::ISO_8859_1) { |f| f.write("\u00e9") }; File.binread(Q) }
show("kw ext const raw") { File.binread(Q) }
show("kw enc pair") { File.open(Q, "w", encoding: "ISO-8859-1:UTF-8") { |f| f.write("\u00e9") }; File.binread(Q) }
show("kw enc pair raw") { File.binread(Q) }
show("kw mode") { File.open(Q, mode: "w:ISO-8859-1") { |f| f.write("\u00e9") }; File.binread(Q) }
show("kw mode raw") { File.binread(Q) }
show("kw both") { File.open(Q, "w:ISO-8859-1", encoding: "UTF-8") { |f| f.write("\u00e9") }; File.binread(Q) }
show("kw both raw") { File.binread(Q) }
show("kw enc ext") { File.open(Q, "w", encoding: "UTF-8", external_encoding: "ISO-8859-1") { |f| f.write("\u00e9") }; File.binread(Q) }
show("kw enc ext raw") { File.binread(Q) }
show("kw undef") { File.open(Q, "w", external_encoding: "ISO-8859-1", undef: :replace) { |f| f.write("a\u3042") }; File.binread(Q) }
show("kw undef raw") { File.binread(Q) }
show("kw undef rep") { File.open(Q, "w", external_encoding: "ISO-8859-1", undef: :replace, replace: "*") { |f| f.write("a\u3042") }; File.binread(Q) }
show("kw undef rep raw") { File.binread(Q) }
show("kw invalid") { File.open(Q, "w", external_encoding: "ISO-8859-1", invalid: :replace) { |f| f.write("a\xFFb") }; File.binread(Q) }
show("kw invalid raw") { File.binread(Q) }
show("kw xml") { File.open(Q, "w", external_encoding: "ISO-8859-1", xml: :text) { |f| f.write("a<\u3042") }; File.binread(Q) }
show("kw xml raw") { File.binread(Q) }
show("kw crlf") { File.open(Q, "w", crlf_newline: true) { |f| f.puts("a") }; File.binread(Q) }
show("kw crlf raw") { File.binread(Q) }
show("kw newline") { File.open(Q, "w", newline: :crlf) { |f| f.puts("a") }; File.binread(Q) }
show("kw newline raw") { File.binread(Q) }
show("kw newline cr") { File.open(Q, "w", newline: :cr) { |f| f.puts("a") }; File.binread(Q) }
show("kw newline cr raw") { File.binread(Q) }
show("kw crlf enc") { File.open(Q, "w", external_encoding: "ISO-8859-1", newline: :crlf) { |f| f.puts("\u00e9") }; File.binread(Q) }
show("kw crlf enc raw") { File.binread(Q) }
show("kw crlf utf16") { File.open(Q, "wb", external_encoding: "UTF-16LE", newline: :crlf) { |f| f.puts("\u00e9") }; File.binread(Q) }
show("kw crlf utf16 raw") { File.binread(Q) }
show("kw crlf utf16 t") { File.open(Q, "w", external_encoding: "UTF-16LE", newline: :crlf) { |f| f.puts("\u00e9") }; File.binread(Q) }
show("kw crlf utf16 t raw") { File.binread(Q) }
show("kw binmode") { File.open(Q, "w", binmode: true) { |f| f.puts("\u00e9"); p f.external_encoding }; File.binread(Q) }
show("kw binmode raw") { File.binread(Q) }
show("kw binmode enc") { File.open(Q, "w", binmode: true, external_encoding: "ISO-8859-1") { |f| f.puts("\u00e9"); p f.external_encoding }; File.binread(Q) }
show("kw binmode enc raw") { File.binread(Q) }
show("kw textmode") { File.open(Q, "w", textmode: true) { |f| f.puts("\u00e9"); p f.external_encoding }; File.binread(Q) }
show("kw textmode raw") { File.binread(Q) }
show("wt") { File.open(Q, "wt") { |f| f.puts("\u00e9"); p f.external_encoding }; File.binread(Q) }
show("wt raw") { File.binread(Q) }
show("wbt") { File.open(Q, "wbt") { |f| f.puts("\u00e9") }; File.binread(Q) }
show("wbt raw") { File.binread(Q) }
show("kw both modes") { File.open(Q, "w", textmode: true, binmode: true) { |f| f.puts("\u00e9") }; File.binread(Q) }
show("kw both modes raw") { File.binread(Q) }
show("File.write") { File.write(Q, "\u00e9", encoding: "ISO-8859-1") }
show("File.write raw") { File.binread(Q) }
show("File.write ext") { File.write(Q, "\u00e9\u3042", external_encoding: "ISO-8859-1", undef: :replace) }
show("File.write ext raw") { File.binread(Q) }
show("File.write mode") { File.write(Q, "\u00e9", mode: "a:ISO-8859-1") }
show("File.write mode raw") { File.binread(Q) }
show("File.write off") { File.write(Q, "\u00e9", 1, encoding: "ISO-8859-1") }
show("File.write off raw") { File.binread(Q) }
show("binwrite") { File.binwrite(Q, "\u00e9".encode("ISO-8859-1")) }
File.binwrite(P, "caf\xE9\nna\xEFve\r\nlast\r")
show("File.read") { File.read(P, encoding: "ISO-8859-1") }
show("File.read pair") { File.read(P, encoding: "ISO-8859-1:UTF-8") }
show("File.read ext int") { File.read(P, external_encoding: "ISO-8859-1", internal_encoding: "UTF-8") }
show("File.read int only") { File.read(P, internal_encoding: "ISO-8859-1") }
show("File.read mode") { File.read(P, mode: "r:ISO-8859-1:UTF-8") }
show("File.read rb") { File.read(P, mode: "rb") }
show("File.read rt") { File.read(P, mode: "rt:ISO-8859-1") }
show("File.read rt2") { File.read(P, mode: "rt", invalid: :replace) }
show("File.read univ") { File.read(P, encoding: "ISO-8859-1", universal_newline: true) }
show("File.read len") { File.read(P, 4, encoding: "ISO-8859-1") }
show("File.read len off") { File.read(P, 4, 2, encoding: "ISO-8859-1:UTF-8") }
show("File.read off") { File.read(P, nil, 2, encoding: "ISO-8859-1:UTF-8") }
show("readlines") { File.readlines(P, encoding: "ISO-8859-1:UTF-8") }
show("readlines chomp") { File.readlines(P, chomp: true, encoding: "ISO-8859-1:UTF-8") }
show("readlines sep") { File.readlines(P, "\u00ef", encoding: "ISO-8859-1:UTF-8") }
show("foreach") { File.foreach(P, encoding: "ISO-8859-1:UTF-8").to_a }
show("foreach blk") { a = []; File.foreach(P, encoding: "ISO-8859-1") { |l| a << l }; a }
show("IO.read") { IO.read(P, encoding: "ISO-8859-1:UTF-8") }
show("bad ext") { File.read(P, encoding: "nope") }
show("bad type") { File.read(P, encoding: 3) }
show("nil enc") { File.read(P, encoding: nil) }
show("nil ext") { File.read(P, external_encoding: nil) }
show("dash int") { File.read(P, external_encoding: "ISO-8859-1", internal_encoding: "-") }
show("nil int") { File.read(P, external_encoding: "ISO-8859-1", internal_encoding: nil) }
show("sym") { File.read(P, encoding: :utf_8) }
show("utf16 text") { File.open(P, "r:UTF-16LE") { |f| f.read } }
show("utf16 conv") { File.open(P, "r:UTF-16LE:UTF-8") { |f| f.read(2) } }
show("utf16 dflt") { File.open(P, "rb:UTF-16LE") { |f| f.read(2) } }
show("rt gets") { File.open(P, "rt") { |f| f.each_line.to_a } }
show("rt read") { File.open(P, "rt") { |f| f.read } }
show("rt encs") { File.open(P, "rt") { |f| [f.external_encoding, f.internal_encoding] } }
[P, Q].each { |f| File.delete(f) if File.exist?(f) }
