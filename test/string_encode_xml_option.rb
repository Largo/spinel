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
