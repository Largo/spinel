# Marshal keeps the encoding a Regexp has from a String: its name is dumped
# beside the source, and a Regexp of the encoding comes back. It was dumped as
# a BINARY one.
def show(r)
  d = Marshal.dump(r)
  p d
  m = Marshal.load(d)
  p [m, m == r, m.encoding, m.fixed_encoding?, m.options]
end

sj = "\x83\x62b".dup.force_encoding("Shift_JIS")
latin = "\xE9".dup.force_encoding("ISO-8859-1")
show(Regexp.new(sj))
show(Regexp.new(latin, Regexp::IGNORECASE))
show(Regexp.new("\xA4\xA2".dup.force_encoding("EUC-JP")))
show(Regexp.new("\x83\x62".dup.force_encoding("Windows-31J")))
show(Regexp.new("\\p{Alpha}".encode("ISO-8859-1")))
show(Regexp.new("b".encode("Shift_JIS")))
show(Regexp.new("\xE9".b))
show(/b/s)
show(/\x83\x62/s)
show(/\xA4\xA2/e)

m = Marshal.load(Marshal.dump([Regexp.new(sj), latin, Regexp.new(latin), nil]))
p m, sj =~ m[0], "a\xE9".dup.force_encoding("ISO-8859-1").sub(m[2], "x")
begin
  "é" =~ m[2]
rescue Encoding::CompatibilityError => e
  p e.message
end
