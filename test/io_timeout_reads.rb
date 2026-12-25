# IO#timeout bounds every read that waits, of a character, a line or to the
# end, with an encoding and without; what was read before stays readable.
def show(label)
  r = begin
    yield
  rescue Exception => e
    [e.class, e.message]
  end
  puts "#{label}: #{r.inspect}"
end
def pipe(enc)
  r, w = IO.pipe
  r.set_encoding(*enc) if enc
  r.timeout = 0.05
  w.write "a"
  yield r, w
  w.close
  r.close
end
[nil, ["ISO-8859-1", "UTF-8"], ["ISO-8859-1"]].each do |enc|
  p enc
  pipe(enc) { |r, w| show("read") { r.read }; w.write "q"; show("after") { r.getc } }
  pipe(enc) { |r, w| show("gets") { r.gets }; w.write "q\n"; show("after") { r.gets } }
  pipe(enc) { |r, w| show("getc") { r.getc }; show("getc") { r.getc } }
  pipe(enc) { |r, w| show("getbyte") { r.getbyte }; show("getbyte") { r.getbyte } }
  pipe(enc) { |r, w| show("read n") { r.read(3) }; w.write "q"; show("after") { r.getc } }
  pipe(enc) { |r, w| r.getc; show("eof?") { r.eof? } }
  pipe(enc) { |r, w| show("each_char") { r.each_char { |c| p c } } }
  pipe(enc) { |r, w| show("readlines") { r.readlines } }
  pipe(enc) { |r, w| show("gets limit") { r.gets(5) } }
end
