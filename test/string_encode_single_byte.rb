# spinel: share
# String#encode and force_encoding between UTF-8, the ISO-8859 and Windows
# code pages and UTF-16/32: the bytes, the encoding's name on the answer, the
# options, and the errors with their readers.
def show(label)
  v = yield
  puts "#{label}: #{v.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

s = "h\u00e9llo w\u00f6rld"
l1 = s.encode("ISO-8859-1")
show("l1 enc") { l1.encoding }
show("l1 bytes") { l1.bytes }
show("l1 bytesize") { l1.bytesize }
show("l1 back") { l1.encode("UTF-8") }
show("l1 back enc") { l1.encode("UTF-8").encoding }
show("l1 eq") { l1.encode("UTF-8") == s }
show("force") { "h\xE9llo".b.force_encoding("ISO-8859-1").encode("UTF-8") }
show("force const") { "h\xE9llo".b.force_encoding(Encoding::ISO_8859_1).encode(Encoding::UTF_8) }
show("cp1252") { "\x80\x93quoted\x94".b.force_encoding("Windows-1252").encode("UTF-8") }
show("cp1252 name") { "abc".encode("CP1252").encoding }
show("euro to latin1") { "\u20ac".encode("ISO-8859-1") }
show("euro to latin15") { "\u20ac".encode("ISO-8859-15").bytes }
show("undef replace") { "a\u20acb".encode("ISO-8859-1", undef: :replace).bytes }
show("undef replace str") { "a\u20acb".encode("ISO-8859-1", undef: :replace, replace: "EUR").bytes }
show("replace alone") { "a\u20acb".encode("ISO-8859-1", replace: "*").bytes }
show("invalid") { "a\xFFb".encode("ISO-8859-1") }
show("invalid replace") { "a\xFFb".encode("ISO-8859-1", invalid: :replace).bytes }
show("utf16le") { "h\u00e9\u{1F600}".encode("UTF-16LE").bytes }
show("utf16be") { "h\u00e9\u{1F600}".encode("UTF-16BE").bytes }
show("utf16") { "h\u00e9".encode("UTF-16").bytes }
show("utf32le") { "h\u00e9".encode("UTF-32LE").bytes }
show("utf16 back") { "h\u00e9\u{1F600}".encode("UTF-16LE").encode("UTF-8") }
show("utf16 bom back") { "\xFF\xFEh\x00\xE9\x00".b.force_encoding("UTF-16").encode("UTF-8") }
show("utf16 enc") { "x".encode("UTF-16LE").encoding }
show("2 arg") { "h\xE9".b.encode("UTF-8", "ISO-8859-1") }
show("2 arg rev") { "h\u00e9".encode("ISO-8859-1", "UTF-8").bytes }
show("latin1 to cp1252") { "h\xE9".b.force_encoding("ISO-8859-1").encode("Windows-1252").bytes }
show("latin1 to ascii") { "h\xE9".b.force_encoding("ISO-8859-1").encode("US-ASCII") }
show("ascii src") { "h\xE9".b.force_encoding("US-ASCII").encode("ISO-8859-1") }
show("binary src") { "h\xE9".b.encode("ISO-8859-1") }
show("to binary") { "h\u00e9".encode("ISO-8859-1").encode("BINARY") }
show("utf7") { "abc".encode("UTF-7") }
show("unknown") { "abc".encode("NOPE-1") }
show("force unknown") { "abc".dup.force_encoding("NOPE-1") }
show("same") { l1.encode("ISO-8859-1").bytes }
show("same enc") { l1.encode("ISO-8859-1").encoding }
show("xml text") { "a<b>&\"c\u00e9".encode("ISO-8859-1", xml: :text).bytes }
show("xml attr") { "a<b>&\"c".encode("US-ASCII", xml: :attr) }
show("xml undef") { "a\u20ac\u{1F600}".encode("ISO-8859-1", xml: :text) }
show("xml same") { "a<b>".encode("UTF-8", xml: :text) }
show("xml bad") { "a".encode("ISO-8859-1", xml: :foo) }
show("fallback hash") { "a\u20acb".encode("ISO-8859-1", fallback: { "\u20ac" => "EUR" }) }
show("fallback proc") { "a\u20acb".encode("ISO-8859-1", fallback: ->(c) { "[#{c.ord}]" }) }
show("fallback nil") { "a\u20acb".encode("ISO-8859-1", fallback: { "x" => "y" }) }
show("crlf") { "a\nb".encode("UTF-16LE", crlf_newline: true).bytes }
show("universal") { "a\r\nb\rc".encode("ISO-8859-1", universal_newline: true).bytes }
show("inspect l1") { l1 }
show("dump l1") { l1.dump }
show("valid") { l1.valid_encoding? }
show("ascii_only") { [l1.ascii_only?, "abc".encode("ISO-8859-1").ascii_only?] }
show("concat") { (l1 + l1).encoding }
show("concat ascii") { (l1 + "abc").encoding }
show("slice") { l1[0, 3].encoding }
show("byteslice") { l1.byteslice(0, 3).encoding }
show("dup") { l1.dup.encoding }
show("upcase") { l1.upcase.encoding }
show("strip") { l1.strip.encoding }
show("interp") { "#{l1}".encoding }
show("b") { l1.b.encoding }
show("force utf8") { l1.dup.force_encoding("UTF-8").encoding }
show("force utf8 valid") { l1.dup.force_encoding("UTF-8").valid_encoding? }
show("compat") { Encoding.compatible?(l1, "abc") }
show("compat2") { Encoding.compatible?(l1, "h\u00e9") }
show("eq enc") { l1.encoding == Encoding::ISO_8859_1 }
show("enc name") { l1.encoding.name }
show("enc to_s") { l1.encoding.to_s }
show("unicode_normalize") { "e\u0301".encode("UTF-16LE").encode("UTF-8").unicode_normalize(:nfc).bytes }
begin
  "a\u20acb".encode("ISO-8859-1")
rescue Encoding::UndefinedConversionError => e
  puts "err: #{e.source_encoding_name} #{e.destination_encoding_name} #{e.error_char.inspect} #{e.error_char.encoding} #{e.source_encoding} #{e.destination_encoding}"
end
begin
  "a\xE3\x81b".encode("UTF-16LE")
rescue Encoding::InvalidByteSequenceError => e
  puts "err: #{e.source_encoding_name} #{e.destination_encoding_name} #{e.error_bytes.inspect} #{e.readagain_bytes.inspect} #{e.incomplete_input?}"
end
begin
  "\x81".b.force_encoding("Windows-1252").encode("ISO-8859-2")
rescue => e
  puts "err: #{e.class} #{e.message}"
  puts "err: #{e.source_encoding_name} #{e.destination_encoding_name} #{e.error_char.inspect} #{e.error_char.encoding}" if e.respond_to?(:error_char)
end
