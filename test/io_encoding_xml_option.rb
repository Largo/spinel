# xml: of an open is all that names a conversion here, with File as ::File.
path = ::File.join(ENV["TMPDIR"] || "/var/tmp", "spinel_io_encoding_xml_#{$$}")
::File.open(path, "w", xml: :text) { |f| f.puts "<é> & \"q\"" }
print ::File.read(path)
::File.open(path, "a", xml: :text) { |f| f << "a" << "<b" }
p ::File.read(path)
::File.delete(path)
