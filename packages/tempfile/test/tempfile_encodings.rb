# Tempfile.new and Tempfile.create in another encoding.
require "tempfile"
def show(l)
  r = begin
    v = yield
    v.is_a?(String) ? [v.encoding.to_s, v.b, v.valid_encoding?] : v
  rescue Exception => e
    [e.class, e.message.lines.first.chomp]
  end
  puts "#{l}: #{r.inspect}"
end


show("tf") { t = Tempfile.new("p7", encoding: "ISO-8859-1"); t.write("é"); t.close; b = File.binread(t.path); t.open; r = [t.external_encoding, t.internal_encoding, t.read, b]; t.close!; r }
show("tf conv") { t = Tempfile.new("p7", encoding: "ISO-8859-1:UTF-8"); t.write("é"); t.rewind; r = [t.external_encoding, t.internal_encoding, t.read]; t.close!; r }
show("tf create") { Tempfile.create("p7", encoding: "ISO-8859-1", undef: :replace) { |t| t.write("é€"); t.flush; [File.binread(t.path), t.external_encoding] } }
show("tf ext") { Tempfile.create("p7", external_encoding: "ISO-8859-1") { |t| t.external_encoding } }
show("tf set") { Tempfile.create("p7") { |t| t.set_encoding("ISO-8859-1", "UTF-8"); t.binmode; [t.external_encoding, t.internal_encoding] } }
show("tf binmode") { Tempfile.create("p7", binmode: true) { |t| [t.external_encoding, t.write("\xE9".b)] } }
