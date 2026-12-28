require_relative "marshal_hooks"

class Pixel < MarshalHooks::Point
  def shown = "#{x}:#{tag}"
end

point = MarshalHooks::Point.new(3, "three")
bytes = Marshal.dump(point)
p bytes.encoding, bytes.sub("MarshalHooks::Point", "P")
again = Marshal.load(bytes)
p again.class, again.x, again.tag, again.equal?(point)
list = Marshal.load(Marshal.dump([point, {at: point}, Pixel.new(4, [1, nil, :a]), MarshalHooks::Text.new(12, nil)]))
p list[0].equal?(list[1][:at]), list[2].shown, list[2].class, list[3].x, list[3].class
begin
  Marshal.dump(MarshalHooks::Bare.new(1, 2))
rescue TypeError => e
  puts e.message
end
