# A StringIO in an encoding past UTF-8 and BINARY: what it is given is
# converted into its encoding, and what it reads carries that name
require "stringio"

def show(label, s)
  puts "#{label}: #{s.nil? ? "nil" : "#{s.b.inspect} #{s.encoding} #{s.valid_encoding?}"}"
end
def err
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

# the way the csv gem writes: a String named first, then the StringIO at its end
str = (+"").force_encoding("ISO-8859-1")
io = StringIO.new(str)
io.seek(0, IO::SEEK_END)
io.set_encoding("ISO-8859-1")
io << "caf\u00e9,1\n"
p io.write("\u00e4", "b")
io.puts "x\u00fc", 12, 1.5, nil, ["\u00f6\n", "z"]
io.print "p\u00df", 3
io.putc "\u00e9rest"
io.putc 0xE8
io.printf("%s!", "\u00c4")
show "latin1", str
show "string", io.string
p io.external_encoding, io.internal_encoding, io.pos
p str.encode("UTF-8")

# read back
io.rewind
show "gets", io.gets
show "getc", io.getc
show "read 2", io.read(2)
show "chomp", io.gets(chomp: true)
show "limit", io.gets(nil, 3)
p io.readlines.map { |l| [l.encoding, l.bytesize] }
show "rest", io.read
io.rewind
io.each_line { |l| p l.encoding; break }
io.rewind
p io.each_char.first(5).map(&:b)
io.rewind
p io.each_codepoint.first(5)

# a character the encoding has not
io = StringIO.new((+"").force_encoding("ISO-8859-1"))
io.write("ok")
err { io.write("\u20ac") }
show "after", io.string
io.write("\xff\xfe".b)
show "binary", io.string

# a String's own encoding is enough, without set_encoding
io = StringIO.new((+"").force_encoding("Windows-1252"))
io.write("\u20ac 5")
show "cp1252", io.string
p io.external_encoding

# a multibyte one
io = StringIO.new(+"")
io.set_encoding(Encoding::Shift_JIS)
io.puts "\u65e5\u672c", "a\u8868"
show "sjis", io.string
io.rewind
show "getc", io.getc
show "limit", io.gets(1)
show "line", io.gets
show "line", io.gets(chomp: true)
p io.gets
io.rewind
p io.each_char.map(&:bytesize)
io.rewind
io.getc
io.ungetc("\u672c")
io.rewind
show "ungetc", io.read
io.ungetc(0x93FA)
io.pos -= 0
show "ungetc int", io.read

# a String in another encoding into a UTF-8 one
io = StringIO.new
io << "\x93\xfa\n".dup.force_encoding("Shift_JIS") << "\xe9".dup.force_encoding("ISO-8859-1")
show "utf8", io.string

# UTF-16
io = StringIO.new(+"")
io.set_encoding("UTF-16LE")
io.puts "a\u00e9", "b\n", ""
io.print 7
show "utf16", io.string
io.rewind
show "gets", io.gets
show "getc", io.getc
show "read", io.read
err { io.rewind; io.gets(",") }

# byte order marks
io = StringIO.new("\xFF\xFEa\0\n\0b\0".b)
p io.set_encoding_by_bom, io.external_encoding, io.pos
show "bom", io.gets
io.write("\u00e9")
show "bom write", io.string
io = StringIO.new("\xFE\xFF\0a".b)
p io.set_encoding_by_bom
show "be", io.read

# the names set_encoding takes
io = StringIO.new(+"abc")
p io.set_encoding("ascii-8bit").external_encoding, io.string.encoding
p io.set_encoding(nil).external_encoding, io.string.encoding
p io.set_encoding("US-ASCII").external_encoding
p io.set_encoding("ISO-8859-15:UTF-8").external_encoding, io.string.encoding
show "read", io.read
# a frozen String keeps its own
io = StringIO.new("\xe9".freeze)
io.set_encoding("ISO-8859-1")
show "frozen", io.read
p io.string.encoding, io.external_encoding
# read into a buffer
io = StringIO.new("\xe9t".dup.force_encoding("ISO-8859-1"))
buf = +""
io.read(nil, buf)
show "buffer", buf
io.rewind
show "pread", io.pread(1, 0)
show "partial", io.readpartial(5)
