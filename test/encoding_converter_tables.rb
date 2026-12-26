# The converter class over the encodings: a text through each of them in
# small outputs and in pieces, what is inserted, and the Japanese encodings
# that share their codes.
C = Encoding::Converter
NAMES = %w[UTF-8 UTF-16LE UTF-16BE UTF-16 UTF-32LE UTF-32 ISO-8859-1 ISO-8859-15 Windows-1252 KOI8-R IBM437 IBM037 EUC-JP
           Shift_JIS Windows-31J ISO-2022-JP CP50220 CP50221 CP51932 eucJP-ms EUC-JIS-2004 EUC-KR CP949 GBK GB18030 Big5
           Big5-HKSCS UTF8-MAC]
TEXT = "a<b>\r\n\u00e9 \u3042\u6f22\u5b57\uff76\uff9e\u0416 \u{1F600}'\"&\n"

def step(c, src, size, **o)
  d = "".b
  log = []
  200.times do
    r = c.primitive_convert(src, d, nil, size, **o)
    e = c.primitive_errinfo
    if e[1]
      log << [r, e[1], e[2], e[3].b, e[4].b]
      c.insert_output("?")
    end
    break if r == :finished || r == :source_buffer_empty
  end
  [d, log]
end

NAMES.each do |n|
  next if n == "UTF-8"
  bytes = TEXT.encode(n, undef: :replace, invalid: :replace).b
  if n != "UTF8-MAC"
    p [n, :out, step(C.new("UTF-8", n), TEXT.dup, 3)]
    c = C.new("UTF-8", n, undef: :replace, crlf_newline: true)
    p [n, :pieces, TEXT.bytes.each_slice(5).map { |b| c.convert(b.pack("C*")).b }, c.finish.b]
    c = C.new("UTF-8", n, xml: :attr)
    p [n, :xml, c.convert(TEXT).b, c.finish.b]
    c = C.new("UTF-8", n)
    d = +""
    p [n, :insert, c.insert_output("b\n<"), c.primitive_convert(+"a", d), d.b, c.insert_output("Q"), c.finish.b]
  end
  p [n, :in, step(C.new(n, "UTF-8"), bytes.dup, 2)]
  c = C.new(n, "UTF-8", universal_newline: true)
  p [n, :back, bytes.bytes.each_slice(3).map { |b| c.convert(b.pack("C*")) }, c.finish]
  next if n == "UTF8-MAC"
  p [n, :bad, step(C.new(n, n == "UTF-16BE" ? "UTF-8" : "UTF-16BE"), "a\xFF\x80\xE3a".b, 5)]
end

JA = %w[CP51932 CP50221 CP50220 EUC-JP eucJP-ms ISO-2022-JP Shift_JIS Windows-31J UTF-8]
JA.each { |a| JA.each { |b| puts "#{a} #{b} #{C.search_convpath(a, b).inspect}" if a != b } }

def enc(s, d, str, **o)
  r = str.dup.force_encoding(s).encode(d, **o)
  puts "#{s}>#{d} #{str.dump} #{r.b.dump}"
rescue EncodingError => e
  puts "#{s}>#{d} #{str.dump}: #{e.class} #{e.message} #{e.source_encoding_name} #{e.destination_encoding_name}"
end
%w[CP50221 CP50220].each do |n|
  ["abc", "\xB4\xC1a", "\x8E\xB6", "\x8E\xB6\x8E\xDE", "\x8E\xB6a", "\xAD\xA1", "\x8E\xE0", "\x8F\xA1\xA1", "\x80", "\xA5\xF7"].each do |s|
    enc("CP51932", n, s)
    enc("CP51932", n, s, invalid: :replace, undef: :replace, replace: "\u30ac")
  end
  ["abc", "\e$B4A\e(B", "\e(I6\e(B", "\xB6", "\xB6\xDE", "\e$B){\e(B", "\e$B4", "\x90", "\e$@4A"].each do |s|
    enc(n, "CP51932", s)
    enc(n, n == "CP50220" ? "CP50221" : "CP50220", s)
  end
end
