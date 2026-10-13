require "stringio"

# A StringIO over a BINARY String reads BINARY Strings, and read(n) is
# BINARY over any String, as CRuby's: they answered UTF-8, so a read
# compared unequal to binary data (chunky_png's PNG signature check).
# spinel: share
bin = "\x89PNG\r\n".b
p StringIO.new(bin, "rb").read(2).encoding
p StringIO.new(bin, "rb").read.encoding
p StringIO.new(bin).read(4) == "\x89PNG".b
io = StringIO.new(bin)
p io.gets.encoding, io.getc, io.read.encoding
p StringIO.new("".b).read.encoding
t = StringIO.new("héllo\nx")
p t.read(2).encoding, t.gets.encoding, t.getc.encoding, t.read.encoding
# a write makes the buffer the StringIO's own; it stays BINARY
w = StringIO.new(+"".b)
w.write("ab")
w.rewind
p w.read.encoding, w.string.encoding
