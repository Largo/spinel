# xorcist.rb -- a stand-in for the C extension of the xorcist gem

module Xorcist
  # The bytes of x under the ones of y, as far as the shorter goes
  def xor!(x, y)
    [x, y].each { |s| raise TypeError, "wrong argument type #{s.nil? ? "nil" : s.class} (expected String)" unless s.is_a?(String) }
    raise FrozenError.new("can't modify frozen String: #{x.inspect}", receiver: x) if x.frozen?
    size = x.bytesize < y.bytesize ? x.bytesize : y.bytesize
    i = 0
    while i < size
      x.setbyte(i, x.getbyte(i) ^ y.getbyte(i))
      i += 1
    end
    x
  end
  module_function :xor!
end
