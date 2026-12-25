# File.new and File.open on a descriptor, an Integer whose kind the compiler
# may or may not know: with a mode String or a flag word, the encodings of the
# mode or of the options, path: and a block. The same calls on a path that
# comes out of a mixed container.
require "tmpdir"

def t(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

path = File.join(Dir.tmpdir, "spinel_file_open_descriptor_#{Process.pid}")
File.binwrite(path, "caf\xE9\n")
fd = -> { IO.sysopen(path) }
mixed = -> { { "fd" => IO.sysopen(path), "path" => path, "word" => :w } }

t("mode") { f = File.new(fd.call, "r:ISO-8859-1:UTF-8"); [f.gets, f.external_encoding, f.path] }
t("encoding") { f = File.new(fd.call, "r", encoding: "ISO-8859-1:UTF-8"); [f.gets, f.external_encoding, f.path] }
t("external") { f = File.new(fd.call, "r", external_encoding: "ISO-8859-1", path: "x"); [f.gets, f.external_encoding, f.path] }
t("binary") { f = File.new(fd.call, external_encoding: "BINARY"); [f.gets, f.external_encoding] }
t("binmode") { f = File.new(fd.call, binmode: true); [f.gets, f.external_encoding] }
t("flags") { f = File.new(fd.call, File::RDONLY); f.gets }
t("open") { File.open(fd.call, "r:ISO-8859-1:UTF-8") { |f| f.gets } }
t("open encoding") { File.open(fd.call, "r", encoding: "ISO-8859-1:UTF-8") { |f| f.gets } }
t("open no block") { f = File.open(fd.call); [f.gets, f.path] }

t("mixed") { f = File.new(mixed.call["fd"], "r:ISO-8859-1:UTF-8"); [f.gets, f.path] }
t("mixed alone") { f = File.new(mixed.call["fd"]); [f.gets, f.external_encoding] }
t("mixed flags") { File.new(mixed.call["fd"], File::RDONLY).gets }
t("mixed encoding") { File.new(mixed.call["fd"], "r", encoding: "ISO-8859-1:UTF-8").gets }
t("mixed path:") { f = File.new(mixed.call["fd"], "r", path: "yy"); [f.gets, f.path] }
t("mixed open") { File.open(mixed.call["fd"], "r:ISO-8859-1:UTF-8") { |f| f.gets } }

t("path") { f = File.new(mixed.call["path"], "r:ISO-8859-1:UTF-8"); [f.gets, f.path == path] }
t("path alone") { f = File.new(mixed.call["path"]); [f.gets, f.path == path] }
t("path flags") { File.open(mixed.call["path"], File::RDONLY) { |f| f.gets } }
t("path encoding") { File.open(mixed.call["path"], encoding: "ISO-8859-1:UTF-8") { |f| f.gets } }
t("path perm") { File.open(mixed.call["path"], "a", 0600) { |f| f.write("x") } }
t("path write") { File.open(mixed.call["path"], "w", encoding: "ISO-8859-1") { |f| f.write("é") } }
t("written") { File.binread(path) }

shown = ->(f) { r = [f.class, f.inspect.sub(/fd \d+/, "fd N"), f.is_a?(File), f.size]; f.close; r << f.inspect }
t("class") { shown[File.new(fd.call)] }
t("class mode") { shown[File.new(fd.call, "r")] }
t("class encoding") { shown[File.new(fd.call, "r", encoding: "UTF-8")] }
t("class path:") { shown[File.new(fd.call, "r", path: "x")] }
t("class no path") { shown[File.new(fd.call, "r", path: "")] }
t("class open") { File.open(fd.call) { |f| shown[f] } }
t("class mixed") { shown[File.new(mixed.call["fd"], "r")] }

t("closed") { File.new(9999, "r") }
t("word") { File.new(mixed.call["word"], "r") }
t("nil") { File.open({ "a" => nil, "b" => 1 }["a"], "r") }
File.delete(path)
