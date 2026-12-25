# String#encode with the xml: option, which escapes the markup characters,
# with a destination and without one
p "<a>".encode("UTF-8", xml: :text)
p "<a href=\"x\">&".encode(xml: :text)
p "<a href=\"x\">&".encode(xml: :attr)
p "é<\u3042>".encode("US-ASCII", xml: :text)
p "é\"\u3042\"".encode("ISO-8859-1", xml: :attr)
p "a\n<b>\n".encode("UTF-16LE", xml: :text, crlf_newline: true).encode("UTF-8")
begin
  "<a>".encode("UTF-16", xml: :other)
rescue ArgumentError => e
  p e.message
end
# the apostrophe is escaped in an attribute only
p "it's".encode(xml: :attr), "it's".encode(xml: :text), "it's \u3042".encode("ISO-8859-1", xml: :attr)
# a replaced first byte comes behind the opening quote
p "\xFFa".encode("ISO-8859-1", "UTF-8", invalid: :replace, xml: :attr)
# the path of a conversion to and from EBCDIC
begin
  "\u20ac".encode("IBM037")
rescue EncodingError => e
  puts e.message
end
begin
  "\x51".dup.force_encoding("IBM037").encode("KOI8-R")
rescue EncodingError => e
  puts e.message
end
