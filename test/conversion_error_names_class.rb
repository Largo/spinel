# A conversion's TypeError names the class of what was there, not "Object":
# an element of pack's directives, a row of transpose.
def err
  yield
rescue TypeError => e
  puts e.message
end
P = Struct.new(:a)
class Own; end
[[1], { a: 1 }, "s", "\xFF".b, :s, nil, true, 1..2, 2.5, P.new(1), Own.new, 3r, 7/2r, Complex(9, 0), String, (1..)].each do |x|
  err { puts [x].pack("C").bytes.inspect }
  err { puts [x].pack("w").bytes.inspect }
  err { puts [x].pack("E").bytesize }
  err { puts [x].pack("a").bytes.inspect }
  err { p [x, [1]].transpose }
end
err { p [2**70, 1].transpose }
err { p [[1], 2**70].transpose }
