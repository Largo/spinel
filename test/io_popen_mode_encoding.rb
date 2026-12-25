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

# a text mode reads every line end as "\n", unless an option says what else
def lines(mode, **opts) = IO.popen(["printf", "a\\r\\nb\\n"], mode, **opts, &:read)
p lines("rt"), lines("r", textmode: true), lines("rt", newline: nil), lines("rt", newline: :universal)
p lines("rt", crlf_newline: true), lines("rt", crlf_newline: false), lines("rt", cr_newline: true), lines("rt", newline: :lf)
def through(mode, text, **opts) = IO.popen(["cat"], mode, **opts) { |io| io.write(text); io.close_write; io.read }
p through("r+t", "a\r\nb"), through("r+t", "a\r\nb", newline: :lf), through("r+", "a\nb", textmode: true, crlf_newline: true)
p lines("rt", lf_newline: false), lines("rt", lf_newline: true)
def refused(mode, **opts) = (lines(mode, **opts) rescue p $!.message)
refused("rt", textmode: false); refused("rt", binmode: false); refused("rb", textmode: true); refused("rb", binmode: true)
refused("r", textmode: true, binmode: true)
p lines("r", textmode: false, binmode: true), lines("rb", textmode: nil)
