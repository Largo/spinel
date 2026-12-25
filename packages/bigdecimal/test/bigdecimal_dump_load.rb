# BigDecimal#_dump and BigDecimal._load, the hooks of Marshal that
# ActiveSupport's MessagePack serializer registers by name. The .expected
# file is CRuby's output with its own bigdecimal.
require "bigdecimal"

x = BigDecimal("123.456")
d = x._dump
puts d
puts d.encoding
puts BigDecimal._load(d) == x
puts BigDecimal("-0.00012")._dump
puts BigDecimal("1e30")._dump
puts BigDecimal("0")._dump
puts BigDecimal("12345678901234567890.5")._dump
puts BigDecimal("Infinity")._dump
puts BigDecimal._load("9:-Infinity").to_s
puts BigDecimal._load(BigDecimal("NaN")._dump).nan?
puts BigDecimal._load("18:0.1e1").to_s
puts x._dump(3)
begin
  BigDecimal._load("abc")
rescue TypeError => e
  puts e.message
end
["9:", "123", ""].each do |payload|
  begin
    BigDecimal._load(payload)
  rescue ArgumentError => e
    puts e.message
  end
end
class Payload
  def to_str = "9:0.1e1"
end
puts BigDecimal._load(Payload.new).to_s
begin
  BigDecimal._load(12)
rescue TypeError => e
  puts e.message
end
