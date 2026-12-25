# The encodings of IO.popen, IO.pipe, IO.new and Kernel#open, and of what
# print, puts and copy_stream write to such a handle.
def show(label)
  v = yield
  puts "#{label}: #{v.inspect}#{v.is_a?(String) ? " " + v.encoding.to_s : ""}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end
require "tmpdir"
P = "#{Dir.tmpdir}/spinel_io_encoding_pipes_#{$$}_p"
Q = "#{Dir.tmpdir}/spinel_io_encoding_pipes_#{$$}_q"
File.binwrite(P, "caf\xE9;na\xEFve\n1;2\n")
show("popen enc") { IO.popen(["cat", P], "r:ISO-8859-1:UTF-8") { |f| f.read } }
show("popen ext") { IO.popen("cat #{P}", external_encoding: "ISO-8859-1") { |f| [f.gets, f.external_encoding] } }
show("popen kw") { IO.popen(["cat", P], "r", encoding: "ISO-8859-1:UTF-8") { |f| f.gets } }
show("popen w") { IO.popen(["sh", "-c", "cat > #{Q}"], "w:ISO-8859-1") { |f| f.write("\u00e9") }; File.binread(Q) }
show("popen rb") { IO.popen(["cat", P], "rb") { |f| f.read } }
show("pipe") { r, w = IO.pipe("ISO-8859-1:UTF-8"); w.binmode; w << "caf\xE9\n".b; w.close; x = [r.gets, r.external_encoding, r.internal_encoding]; r.close; x }
show("pipe2") { r, w = IO.pipe("ISO-8859-1", "UTF-8"); w << "caf\xE9\n".b; w.close; x = [r.gets, r.external_encoding, r.internal_encoding]; r.close; x }
show("pipe3") { r, w = IO.pipe(Encoding::ISO_8859_1); w << "caf\xE9\n".b; w.close; x = [r.gets, r.external_encoding, r.internal_encoding, w.external_encoding]; r.close; x }
show("pipe set") { r, w = IO.pipe; w.set_encoding("ISO-8859-1"); w << "caf\u00e9\n"; w.close; r.set_encoding("ISO-8859-1:UTF-8"); x = r.read; r.close; x }
show("io new") { fd = IO.sysopen(P); f = IO.new(fd, "r:ISO-8859-1:UTF-8"); x = [f.gets, f.external_encoding]; f.close; x }
show("io new kw") { fd = IO.sysopen(P); f = IO.new(fd, "r", external_encoding: "ISO-8859-1", internal_encoding: "UTF-8"); x = [f.gets, f.external_encoding]; f.close; x }
show("io new kwmode") { fd = IO.sysopen(P); f = IO.new(fd, mode: "r:ISO-8859-1:UTF-8"); x = [f.gets, f.external_encoding]; f.close; x }
show("for_fd") { fd = IO.sysopen(P); f = IO.for_fd(fd, "r", encoding: "ISO-8859-1"); x = [f.gets, f.external_encoding]; f.close; x }
show("file new fd") { fd = IO.sysopen(P); f = File.new(fd, "r:ISO-8859-1:UTF-8"); x = f.gets; f.close; x }
show("kernel open") { open(P, "r:ISO-8859-1:UTF-8") { |f| f.gets } }
show("kernel open kw") { open(P, encoding: "ISO-8859-1:UTF-8") { |f| f.gets } }
show("kernel open kw2") { open(P, "r", encoding: "ISO-8859-1:UTF-8", &:read) }
show("file new") { f = File.new(P, "r", encoding: "ISO-8859-1:UTF-8"); x = f.read; f.close; x }
show("copy_stream") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| File.open(Q, "w") { |g| IO.copy_stream(f, g) } }; File.binread(Q) }
show("copy_stream after") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.getc; File.open(Q, "w") { |g| IO.copy_stream(f, g) } }; File.binread(Q) }
show("print") { File.open(Q, "w:ISO-8859-1") { |f| f.print("\u00e9", 1, :"\u00e4"); f << "\u00fc" << 2; f.puts(["\u00f6", ["\u00e0"]]); f.puts; f.printf("%s-%d", "\u00e9", 3); f.putc("\u00e9x"); f.putc(65) }; File.binread(Q) }
show("line consts") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.each_line(";").to_a } }
show("line limit") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.each_line(3).to_a } }
show("inplace") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.readline("\u00ef") } }
show("lazy") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| f.each_line.lazy.map(&:chomp).first(1) } }
show("sorted") { File.foreach(P, encoding: "ISO-8859-1:UTF-8").map(&:upcase).sort }
show("to_a") { IO.readlines(P, encoding: "ISO-8859-1:UTF-8") }
show("append") { File.binwrite(Q, "x"); File.open(Q, "a:ISO-8859-1") { |f| f << "\u00e9" }; File.binread(Q) }
show("rplus") { File.open(Q, "r+:ISO-8859-1:UTF-8") { |f| a = f.read; f.write("\u00e4"); f.seek(0); [a, f.read] } }
show("flags") { File.open(Q, File::RDWR | File::CREAT | File::TRUNC, 0644, encoding: "ISO-8859-1") { |f| f.write("\u00e9"); f.rewind; [f.read, f.external_encoding] } }
show("flags raw") { File.binread(Q) }
show("stdout enc") { $stdout.set_encoding("ISO-8859-1"); e = [$stdout.external_encoding, $stdout.internal_encoding]; $stdout.set_encoding(nil, nil); e }
show("string while") { File.open(P, "r:ISO-8859-1:UTF-8") { |f| a = []; until f.eof?; a << f.readline.chomp.split(";"); end; a } }
[P, Q].each { |f| File.delete(f) if File.exist?(f) }
