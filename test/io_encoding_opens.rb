# How a handle that is not a plain File.open takes its encodings: IO.popen,
# IO.new and IO#reopen, with a byte order mark, a binary mode and the default
# encodings; what a refused encoding leaves behind; options with no encoding.
require "tmpdir"
PATH = File.join(Dir.tmpdir, "spinel_io_encoding_opens_#{$$}")
def show(label)
  r = begin
    yield
  rescue SystemCallError => e
    e.class
  rescue Exception => e
    [e.class, e.message]
  end
  puts "#{label}: #{r.inspect}"
end
def shut(f)
  r = yield f
  f.close
  r
end

# popen leaves the byte order mark, IO.new strips it, reopen leaves it
show("popen bom") { IO.popen(["printf", "\\357\\273\\277ok"], "r:BOM|UTF-8") { |f| f.read.b } }
show("popen bom kw") { IO.popen(["printf", "\\357\\273\\277ok"], "r", encoding: "BOM|UTF-8") { |f| [f.read.b, f.external_encoding] } }
show("popen bom utf16") { IO.popen(["printf", "\\377\\376o\\000k\\000"], "rb:BOM|UTF-16LE:UTF-8") { |f| f.read.b } }
File.binwrite(PATH, "\xEF\xBB\xBFhey\nyou\n")
show("new bom") { shut(IO.new(IO.sysopen(PATH), "r:BOM|UTF-8")) { |f| [f.read, f.external_encoding] } }
show("new bom kw") { shut(IO.new(IO.sysopen(PATH), "r", encoding: "BOM|UTF-8")) { |f| [f.read, f.external_encoding] } }
show("reopen bom") { f = File.open(PATH); f.reopen(PATH, "r:BOM|UTF-8"); shut(f) { |g| g.read.b } }

# the mode of a reopen decides whether UTF-16 has the binary mode it needs
File.binwrite(PATH, "h\0i\0\n\0")
show("reopen rb") { f = File.open(PATH, "r"); f.reopen(PATH, "rb:UTF-16LE"); shut(f) { |g| [g.read.b, g.external_encoding, g.binmode?] } }
show("reopen r") { f = File.open(PATH, "rb"); f.reopen(PATH, "r:UTF-16LE"); f.read }
show("reopen conv") { f = File.open(PATH, "r"); f.reopen(PATH, "rb:UTF-16LE:UTF-8"); shut(f) { |g| g.read } }
show("reopen w") { f = File.open(PATH, "r"); f.reopen(PATH, "w:ISO-8859-1"); f.write("é"); f.close; File.binread(PATH) }

# an encoding that is refused starts no command
File.delete(PATH)
show("popen refused") { IO.popen(["sh", "-c", "echo ran > '#{PATH}'"], "r:UTF-16LE") { |f| f.read } }
sleep 0.05
p File.exist?(PATH)

# text that reaches a full device raises, converted or not
full = File.exist?("/dev/full")
show("full") { full ? File.write("/dev/full", "é" * 10, encoding: "ISO-8859-1") : raise(Errno::ENOSPC) }
show("full mode") { full ? File.write("/dev/full", "é" * 10, mode: "w:ISO-8859-1") : raise(Errno::ENOSPC) }
show("full plain") { full ? File.write("/dev/full", "é" * 10) : raise(Errno::ENOSPC) }

# xml: with no encoding escapes what is written, and nothing that is read
show("xml w") { File.open(PATH, "w", xml: :text) { |f| f.puts "<é>"; f << "a&b"; f.print "<"; f.printf("%s", ">") }; File.read(PATH) }
show("xml wb") { File.open(PATH, "wb", xml: :text) { |f| f.write("<é>\n") }; File.binread(PATH) }
show("xml crlf") { File.open(PATH, "w", xml: :text, crlf_newline: true) { |f| f.write("<é>\n") }; File.binread(PATH) }
show("xml write") { File.write(PATH, "<é>", xml: :text); File.read(PATH) }
show("xml read") { File.binwrite(PATH, "a<b"); [File.read(PATH, xml: :text), File.read(PATH, encoding: "ISO-8859-1:UTF-8", xml: :text)] }

# the default encodings
File.binwrite(PATH, "\xE9t\xE9\n")
Encoding.default_external = "ISO-8859-1"
Encoding.default_internal = "UTF-8"
def encs(f) = [f.read, f.external_encoding, f.internal_encoding]
show("new") { shut(IO.new(IO.sysopen(PATH))) { |f| encs(f) } }
show("new r") { shut(IO.new(IO.sysopen(PATH), "r")) { |f| encs(f) } }
show("new rb") { shut(IO.new(IO.sysopen(PATH), "rb")) { |f| encs(f) } }
show("new kept") { shut(IO.new(IO.sysopen(PATH), "r", autoclose: false)) { |f| encs(f) } }
show("for_fd") { shut(IO.for_fd(IO.sysopen(PATH))) { |f| encs(f) } }
show("file") { shut(File.new(IO.sysopen(PATH), "r")) { |f| encs(f) } }
show("popen") { IO.popen(["printf", "\\351"]) { |f| encs(f) } }
show("new w") { f = IO.new(IO.sysopen(PATH, File::WRONLY | File::TRUNC), "w"); f << "é"; f.close; File.binread(PATH) }
File.delete(PATH)
