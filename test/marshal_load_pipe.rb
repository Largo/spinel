# Marshal.load(io) reads one dump and leaves what follows it in the stream: it
# read to the end of the file, so an open pipe waited for ever and the second
# of two dumps was lost.
r, w = IO.pipe
Marshal.dump([1, "a", :s, nil, 2.5], w)
Marshal.dump({ b: [true, 2**70], "k" => 1..3 }, w)
p Marshal.load(r)
p Marshal.load(r)
Marshal.dump("x" * 300, w)
w.write "rest"
w.close
p Marshal.load(r).size
p r.read
begin
  Marshal.load(r)
rescue EOFError => e
  puts e.message
end
