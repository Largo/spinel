# IO.popen with a mode that names an encoding to convert to: what is
# written reaches the child converted, and what is read comes back so
require "tmpdir"

PATH = File.join(Dir.tmpdir, "spinel_popen_enc_#{Process.pid}")
def write_to_child
  IO.popen(["sh", "-c", "cat > #{PATH}; exit 4"], "w:UTF-16LE") { |io| io.write("caf\u00e9\n") }
  p $?.to_i >> 8
end

write_to_child
p File.binread(PATH)
IO.popen(["cat", PATH], "rb:UTF-16LE:UTF-8") { |io| p io.read }
File.delete(PATH)
