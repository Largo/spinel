# STDIN is open before the program runs: its reads answer the default external
# encoding of the moment and convert to no internal one, until #set_encoding
# names its encodings. ARGF reads it under the same rule.
def show(s) = p(s && [s.b, s.encoding.to_s, s.valid_encoding?])
Encoding.default_internal = "UTF-8"
Encoding.default_external = "ISO-8859-1"
show $stdin.gets
p $stdin.external_encoding, $stdin.internal_encoding
Encoding.default_external = "UTF-8"
show $stdin.gets
p $stdin.external_encoding, $stdin.internal_encoding
Encoding.default_external = "BINARY"
show $stdin.gets
p $stdin.external_encoding, $stdin.internal_encoding
Encoding.default_external = "Windows-1252"
show ARGF.gets
$stdin.set_encoding("ISO-8859-15:UTF-8")
Encoding.default_external = "ISO-8859-1"
show $stdin.gets
p $stdin.external_encoding, $stdin.internal_encoding
show ARGF.gets
show $stdin.getc
GC.start
show ARGF.read
Encoding.default_internal = nil
Encoding.default_external = "UTF-8"
