# Encodings of a handle at its edges: a text mode of IO.popen, a separator
# with a NUL, both directions of one handle, File.open by flags and #reopen
# under other default encodings, #reopen onto another IO, many files of ARGF.
require "tmpdir"
PATH = File.join(Dir.tmpdir, "spinel_io_encoding_edges_#{$$}")
OTHER = "#{PATH}_2"
def show(label)
  r = begin
    yield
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
def state(f)
  shut(f) { |g| [g.read, g.external_encoding, g.internal_encoding] }
end

# "t" reads every line end as "\n"
CRLF = ["printf", "a\\r\\nb\\rc\\n"]
show("popen r") { IO.popen(CRLF, "r") { |f| f.read } }
show("popen rt") { IO.popen(CRLF, "rt") { |f| f.read } }
show("popen rt conv") { IO.popen(CRLF, "rt:ISO-8859-1:UTF-8") { |f| f.read } }
show("popen rt one") { IO.popen(CRLF, "rt:ISO-8859-1") { |f| [f.read, f.external_encoding] } }
show("popen textmode") { IO.popen(CRLF, "r", textmode: true) { |f| f.gets } }
show("popen textmode off") { IO.popen(CRLF, "r", textmode: false) { |f| f.gets } }
show("popen rt+") { IO.popen(["cat"], "rt+") { |f| f.write("a\r\nb"); f.close_write; f.read } }
show("popen r+t") { IO.popen(["cat"], "r+t") { |f| f.write("a\r\n"); f.close_write; f.gets } }
show("popen wt") { IO.popen(["cat"], "wt") { |f| f.write("w\n") } }

# a separator is its bytes, a NUL among them
File.binwrite(PATH, "a\nb\n\0c\nd")
show("gets nul") { File.open(PATH) { |f| f.gets("\n\0") } }
show("gets nul conv") { File.open(PATH, "r:ISO-8859-1:UTF-8") { |f| f.gets("\n\0") } }
show("gets nul one") { File.open(PATH, "r:ISO-8859-1") { |f| f.gets("\n\0") } }
show("readlines nul") { File.readlines(PATH, "\n\0", encoding: "ISO-8859-1") }

# a read and a write replace with what their own target has
File.binwrite(PATH, "\x00\xD8a\0b\0\x00\xD8c\0d\0")
show("both ways") do
  File.open(PATH, "r+b:UTF-16LE:ISO-8859-1", invalid: :replace) do |f|
    r = [f.getc, f.getc]
    f.seek(0, IO::SEEK_END)
    f.write("\u00e9".encode("ISO-8859-1"))
    f.seek(6)
    r << f.getc << f.getc << f.read
  end
end

# the other IO's encodings and mode come with a reopen
File.binwrite(PATH, "\xE9t\xE9\n")
File.binwrite(OTHER, "h\0i\0")
show("reopen io") { f = File.open(PATH, "rb"); g = File.open(PATH, "r:ISO-8859-1:UTF-8"); f.reopen(g); g.close; state(f) }
show("reopen io plain") { f = File.open(PATH, "r:ISO-8859-1:UTF-8"); g = File.open(PATH, "rb"); f.reopen(g); g.close; state(f) }
show("reopen io wide") { f = File.open(PATH); g = File.open(OTHER, "rb:UTF-16LE:UTF-8"); f.reopen(g); g.close; state(f) }
show("reopen io writes") { f = File.open(OTHER, "w"); g = File.open(PATH, "w:ISO-8859-1"); f.reopen(g); g.close; f.write("é"); f.close; File.binread(PATH) }

# the default encodings, and a mode that names others
File.binwrite(PATH, "\xE9t\xE9\n")
Encoding.default_external = "ISO-8859-1"
Encoding.default_internal = "UTF-8"
show("reopen r") { f = File.open(File::NULL); f.reopen(PATH, "r"); state(f) }
show("reopen r+") { f = File.open(File::NULL); f.reopen(PATH, "r+"); state(f) }
show("reopen rb") { f = File.open(File::NULL); f.reopen(PATH, "rb"); state(f) }
show("reopen kept") { f = File.open(File::NULL, "rb"); f.reopen(PATH); state(f) }
show("reopen io") { f = File.open(File::NULL, "rb"); g = File.open(PATH); f.reopen(g); g.close; state(f) }
Encoding.default_internal = nil
Encoding.default_external = "UTF-16LE"
show("flags") { state(File.open(PATH, File::RDONLY, encoding: "UTF-8")) }
show("flags kw") { state(File.open(PATH, "r", flags: File::NONBLOCK, encoding: "ISO-8859-1:UTF-8")).then { |s, e, i| [s.b, e, i] } }
show("literal") { state(File.open(PATH, encoding: "UTF-8")) }
show("literal b") { state(File.open(PATH, "r", encoding: "BINARY")) }
# what they refuse empties no file
show("flags refused") { File.open(PATH, File::RDWR | File::TRUNC) { |f| f.read } }
show("w+ refused") { File.open(PATH, "w+") { |f| f.read } }
show("reopen refused") { f = File.open(File::NULL, "rb"); f.reopen(PATH, "w+") }
p File.size(PATH)
show("flags empties") { state(File.open(PATH, File::RDWR | File::TRUNC, encoding: "UTF-8")) }
p File.size(PATH)
show("reopen w") { f = File.open(File::NULL, "rb"); f.reopen(PATH, "w"); f.write("é"); f.close; File.binread(PATH) }

# a pipe and a descriptor take the encodings they are given ahead of the defaults
show("popen enc") { IO.popen(["printf", "ok"], "r:UTF-8") { |f| f.read } }
show("popen b") { IO.popen(["cat"], "r+b") { |f| f.write("ok"); f.close_write; [f.read, f.external_encoding] } }
show("popen w") { IO.popen(["cat"], "w") { |f| f.write("w\n") } }
show("popen refused") { IO.popen(["printf", "ok"]) { |f| f.read } }
show("new enc") { state(IO.new(IO.sysopen(PATH), "r", encoding: "UTF-8")).then { |s, *r| [s.b, *r] } }
show("new refused") { IO.new(IO.sysopen(PATH), "r") }

# text that is written converts from the default internal encoding, bytes do not
Encoding.default_internal = "UTF-8"
show("write") { File.write(PATH, "é"); File.binread(PATH) }
show("write a") { File.write(PATH, "é", mode: "a"); File.binread(PATH) }
show("write at") { File.write(PATH, "é", 1); File.binread(PATH) }
show("write perm") { File.write(PATH, "é", perm: 0600); File.binread(PATH) }
show("write wb") { File.write(PATH, "é", mode: "wb"); File.binread(PATH) }
show("write enc") { File.write(PATH, "é", encoding: "ISO-8859-1"); File.binread(PATH) }
show("write bytes") { File.write(PATH, "é".b) }
show("binwrite") { File.binwrite(PATH, "é"); File.binread(PATH) }
show("binwrite a") { File.binwrite(PATH, "é", mode: "a"); File.binread(PATH) }
show("binwrite at") { File.binwrite(PATH, "é", 1); File.binread(PATH) }
show("binwrite enc") { File.binwrite(PATH, "é", encoding: "ISO-8859-1"); File.binread(PATH) }
File.binwrite(PATH, "a\nb\n")
show("readlines") { File.readlines(PATH, encoding: "UTF-8") }
show("foreach") { File.foreach(PATH, encoding: "UTF-8").to_a }

# IO.copy_stream copies the bytes, whatever the encodings of its ends
Encoding.default_internal = nil
Encoding.default_external = "UTF-8"
File.binwrite(PATH, "\xC3\xA9\n")
def copied(**opts, &b) = [File.open(OTHER, "w", **opts, &b), File.binread(OTHER)]
def any(io) = [io, OTHER, nil].first
show("copy") { copied(encoding: "ISO-8859-1") { |f| IO.copy_stream(PATH, f) } }
show("copy any") { copied(encoding: "ISO-8859-1") { |f| IO.copy_stream(PATH, any(f)) } }
show("copy some") { copied(encoding: "ISO-8859-1") { |f| IO.copy_stream(PATH, f, 1) } }
show("copy after") { copied(encoding: "UTF-16LE:UTF-8") { |f| f.write("a"); IO.copy_stream(PATH, f) } }
show("copy crlf") { copied(crlf_newline: true) { |f| IO.copy_stream(PATH, f) } }
show("copy from io") { File.open(PATH, "r:ISO-8859-1:UTF-8") { |s| copied(encoding: "ISO-8859-1") { |f| IO.copy_stream(s, f) } } }
show("copy to path") { File.open(PATH, "r:ISO-8859-1:UTF-8") { |s| [IO.copy_stream(s, OTHER), File.binread(OTHER)] } }

# an option of the line ends takes the place of what the text mode does, false too
File.binwrite(PATH, "a\r\nb\n")
show("text") { [{}, { newline: nil }, { newline: :lf }, { crlf_newline: nil }, { crlf_newline: false }, { universal_newline: false }].map { |o| File.open(PATH, "rt", **o, &:read) } }

# ARGF.read joins its files
Encoding.default_external = "ISO-8859-1"
Encoding.default_internal = "UTF-8"
File.binwrite(PATH, "\xE9\n" * 10)
File.binwrite(OTHER, "")
ARGV.replace([OTHER] + [PATH] * 500 + [OTHER])
show("argf") { s = ARGF.read; [s.encoding, s.size, s.count("é"), s.valid_encoding?] }
File.delete(PATH, OTHER)
