# ARGF opens its files in the default encodings: lines end where those of the
# default external encoding do, and the default internal one converts.
require "tmpdir"
A = File.join(Dir.tmpdir, "spinel_encoding_argf_#{$$}_a")
B = File.join(Dir.tmpdir, "spinel_encoding_argf_#{$$}_b")
def show(s) = p(s && [s.b, s.encoding.to_s, s.valid_encoding?])
File.binwrite(A, "M\xFCl\n\xE4\nxyz\n\xE9".b)
File.binwrite(B, "a\n\u010Ab\n\u0A0Ac\u00E9\nd".encode("UTF-16LE").b)

ARGV.replace([A, A])
Encoding.default_external = "ISO-8859-1"
show ARGF.gets
show ARGF.gets("y")
show ARGF.read
Encoding.default_internal = "UTF-8"
ARGV.replace([A, A])
show ARGF.gets
show ARGF.gets(nil, 3)
show ARGF.gets
show ARGF.read
Encoding.default_external = "UTF-16LE"
ARGV.replace([B, B])
show ARGF.gets
show ARGF.gets
show ARGF.gets
show ARGF.gets
show ARGF.read
ARGV.replace([B, B])
ARGF.each_line { |l| show l }
ARGV.replace([B])
p ARGF.readlines.map { |l| l.encoding.to_s + l }
Encoding.default_internal = nil
Encoding.default_external = "UTF-8"
File.delete(A, B)
