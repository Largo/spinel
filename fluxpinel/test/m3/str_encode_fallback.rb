# String#encode with fallback: what stands for a character that the
# destination does not have
def try
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

ref = ->(c) { "&##{c.ord};" }
try { "a\u00E9\u20ACb".encode("US-ASCII", fallback: ref) }
try { "a\u00E9\u20ACb".encode("UTF-8", fallback: ref) }
try { "plain".encode("US-ASCII", fallback: ref) }
try { "a\u20ACb".encode("US-ASCII", fallback: { "\u20AC" => "EUR" }) }
try { "a\u20ACb".encode("US-ASCII", fallback: {}) }
try { "a\u20ACb".encode("US-ASCII", fallback: Hash.new { |_, c| "<#{c.bytesize}>" }) }
def name_of(c) = "[#{c.ord.to_s(16)}]"
try { "\u65E5\u672C".encode(Encoding::US_ASCII, fallback: method(:name_of)) }
# undef: :replace comes first
try { "a\u20ACb".encode("US-ASCII", fallback: ref, undef: :replace) }
# a broken byte is no character for the fallback
try { "a\xFFb".encode("US-ASCII", fallback: ref, invalid: :replace) }
try { "a\xFFb".encode("US-ASCII", fallback: ref) }
try { "a\xFF\u00E9".b.encode("UTF-8", fallback: ->(c) { "<#{c.unpack1("H*")}>" }) }
s = +"x\u00E9"
try { s.encode!("US-ASCII", fallback: ref) }
p s
# a stray continuation byte after a whole character is a broken byte of its own
try { "\u00E9\x80".encode("US-ASCII", invalid: :replace, replace: "?", fallback: { "\u00E9" => "e" }) }
# the source encoding named decides what a character is
try { "\xC3\xA9".b.encode("US-ASCII", "UTF-8", fallback: { "\u00E9" => "e" }) }
try { "a\u00E9".encode("UTF-8", "BINARY", fallback: ->(c) { "<#{c.unpack1("H*")}>" }) }
# replace: with no invalid: stands for undef: too, and comes first
try { "\u00E9".encode("US-ASCII", replace: "?", fallback: { "\u00E9" => "e" }) }
try { "\u00E9".encode("US-ASCII", replace: "?", invalid: :replace, fallback: { "\u00E9" => "e" }) }
# the result has the encoding named
try { "\u00E9".encode("US-ASCII", fallback: { "\u00E9" => "e" }).encoding }
try { "\u00E9".b.encode("UTF-8", fallback: ->(c) { "?" }).encoding }
