# Reading a file in another encoding, as its bytes ("r:ISO-8859-1") and
# converted ("r:ISO-8859-1:UTF-8"): lines, characters, reads by length,
# the position after each, and what is pushed back.
def show(label)
  v = yield
  puts "#{label}: #{v.inspect}#{v.is_a?(String) ? " " + v.encoding.to_s : ""}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end
require "tmpdir"
P = "#{Dir.tmpdir}/spinel_io_encoding_read_#{$$}_p"
Q = "#{Dir.tmpdir}/spinel_io_encoding_read_#{$$}_q"
File.binwrite(P, "caf\xE9\nna\xEFve\r\nlast")
show("read ext") { File.open(P, "r:ISO-8859-1") { |f| f.read } }
show("read ext int") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.read } }
show("gets ext") { File.open(P, "r:ISO-8859-1") { |f| f.gets } }
show("gets int") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| [f.gets, f.gets, f.gets, f.gets, f.lineno, f.eof?] } }
show("pos after") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.gets; f.pos } }
show("read n after") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.gets; f.read(2) } }
show("read n first") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| [f.read(4), f.read(4).encoding, f.gets] } }
show("getbyte after") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.gets; f.getbyte } }
show("readbyte after") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.gets; f.readbyte } }
show("readpartial after") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.gets; f.readpartial(3) } }
show("read_nonblock after") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.gets; f.read_nonblock(3) } }
show("each_byte after") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.gets; f.each_byte.to_a } }
show("ungetbyte after") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.gets; f.ungetbyte(65); f.read } }
show("pread after") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.gets; f.pread(3, 0) } }
show("seek after") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.gets; f.seek(0); f.gets } }
show("pos= after") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.gets; f.pos = 2; f.gets } }
show("rewind after") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.gets; f.rewind; f.gets } }
show("getc") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| 5.times.map { f.getc } } }
show("getc enc") { File.open(P, "r:ISO-8859-1") { |f| 5.times.map { f.getc } } }
show("getc encs") { File.open(P, "r:ISO-8859-1") { |f| f.getc.encoding } }
show("ungetc") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.getc; f.ungetc("\u00e9"); [f.getc, f.gets] } }
show("ungetc first") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.ungetc("\u00e9"); [f.getc, f.gets] } }
show("ungetc ext") { File.open(P, "r:ISO-8859-1") { |f| f.ungetc("\u00e9"); f.gets } }
show("ungetc int") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.ungetc(0xe9); f.gets } }
show("ungetc int ext") { File.open(P, "r:ISO-8859-1") { |f| f.ungetc(0xe9); f.gets } }
show("ungetc int big") { File.open(P, "r:ISO-8859-1") { |f| f.ungetc(0x3042); f.gets } }
show("each_char") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.each_char.to_a.join("|") } }
show("each_line") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.each_line.to_a } }
show("each_line chomp") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.each_line(chomp: true).to_a } }
show("readlines") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.readlines(chomp: true) } }
show("readline") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.read; f.readline } }
show("readchar") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.read; f.readchar } }
show("limit") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| [f.gets(4), f.gets(1), f.gets("v", 3), f.gets("v"), f.gets(nil)] } }
show("limit ext") { File.open(P, "r:ISO-8859-1") { |f| [f.gets(4), f.gets(1), f.gets("v", 3), f.gets("v"), f.gets(nil)] } }
show("sep") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| [f.gets("\u00e9"), f.gets("\u00ef")] } }
show("sep ext") { File.open(P, "r:ISO-8859-1") { |f| f.gets("\u00e9") } }
show("sep ext ok") { File.open(P, "r:ISO-8859-1") { |f| f.gets("\u00e9".encode("ISO-8859-1")) } }
show("eof") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| a = f.eof?; f.gets; b = f.eof?; f.read; [a, b, f.eof?] } }
show("read end") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.read; [f.read, f.read.encoding, f.read(1), f.gets, f.getc] } }
show("read end ext") { File.open(P, "r:ISO-8859-1") { |f| f.read; [f.read, f.read.encoding] } }
show("readbuf") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| b = +""; f.read(nil, b); [b, b.encoding] } }
show("readbuf ext") { File.open(P, "r:ISO-8859-1") { |f| b = +""; f.read(nil, b); [b, b.encoding] } }
show("encs") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| [f.external_encoding, f.internal_encoding] } }
show("encs ext") { File.open(P, "r:ISO-8859-1") { |f| [f.external_encoding, f.internal_encoding] } }
show("encs same") { File.open(P, "r:ISO-8859-1:ISO-8859-1") { |f| [f.external_encoding, f.internal_encoding] } }
show("encs bin") { File.open(P, "r:BINARY:UTF-8") { |f| [f.external_encoding, f.internal_encoding, f.gets] } }
show("encs int bin") { File.open(P, "r:ISO-8859-1:BINARY") { |f| [f.external_encoding, f.internal_encoding, f.gets] } }
show("encs w") { File.open(Q, "w:ISO-8859-1:UTF-8") { |f| [f.external_encoding, f.internal_encoding] } }
show("encs w ext") { File.open(Q, "w:ISO-8859-1") { |f| [f.external_encoding, f.internal_encoding] } }
show("encs bad") { File.open(P, "r:nope") { |f| [f.external_encoding, f.internal_encoding] } }
show("encs bad int") { File.open(P, "r:ISO-8859-1:nope") { |f| [f.external_encoding, f.internal_encoding, f.gets] } }
show("encs dash") { File.open(P, "r:ISO-8859-1:-") { |f| [f.external_encoding, f.internal_encoding, f.gets] } }
show("encs closed") { f = File.open(P, "r:ISO-8859-1:UTF-8"); f.close; [f.external_encoding, f.internal_encoding] }
show("r+") { File.open(P, "r+:ISO-8859-1:UTF-8") { |f| f.gets; f.seek(0, 2); f.write("\u00fc"); f.rewind; f.read } }
show("raw") { File.binread(P) }
File.binwrite(P, "caf\xE9\nna\xEFve\r\nlast")
show("no converter") { File.open(P, "r:UTF-7:UTF-8") { |f| f.gets } }
show("no converter2") { File.open(P, "r:IBM037:Emacs-Mule") { |f| f.gets } }
[P, Q].each { |f| File.delete(f) if File.exist?(f) }
