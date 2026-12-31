# U+0A00 has the bytes of a newline of the other byte order: a line's chomp takes no U+0D00 with it
x = "x\u0D00\u0A00y\u0A00"
%w[UTF-16LE UTF-16BE UTF-32LE UTF-32BE].each do |e|
  s = "\u0A00".encode(e)
  p x.encode(e).each_line(s, chomp: true).to_a.map(&:bytes)
  p "x\r\ny\n".encode(e).each_line("\n".encode(e), chomp: true).to_a.map(&:bytes)
  p "x\r\ny\n".encode(e).each_line("\n".encode(e)).to_a.map(&:bytes)
end

# a String repeated no times is an empty one, which goes with any encoding
bytes = "\xFF".b
wide = "ab".encode("UTF-16LE")
[0, 1].each do |n|
  begin
    x = "#{bytes}#{wide * n}"
    p x, x.encoding
  rescue => e
    p e.class
  end
  begin
    x = "é#{wide * n}"
    p x, x.encoding
  rescue => e
    p e.class
  end
  x = "#{wide * n}"
  p x.bytes, x.encoding
end
x = "#{"é" * 0}#{"x" * 3}#{"" * 5}|"
p x, x.encoding

# numbers joined by a wide separator
sep = ", ".encode("UTF-16LE")
begin; [1, 2].join(sep); rescue => e; p e.class; end
p [nil, nil].join(sep).bytes, [1].join(sep)
