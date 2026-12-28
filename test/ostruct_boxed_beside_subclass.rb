# A plain OpenStruct in a boxed slot beside an object of a subclass, whose Ruby class has to_h, dig and delete_field
# as methods of the program: both answer them.
require "ostruct"
class Config < OpenStruct
  def port = self[:port] || 80
end
[Config.new(host: "a"), OpenStruct.new(host: "b", port: 1)].each do |i|
  p i.to_h
  p i.dig(:host), i.dig("host"), i.dig(:none)
  p i.delete_field(:host)
  p i.to_h
  begin
    i.delete_field(:none)
  rescue NameError => e
    puts e.class, e.message
  end
  begin
    i.dig(1)
  rescue TypeError => e
    puts e.message
  end
  p i.respond_to?(:port), i.port
  p i.size
  i.size = 4
  p i.size, i[:size], i["size"]
  p i.dup == i, i.eql?(i.dup), i.hash == i.dup.hash
end
p OpenStruct.new(a: OpenStruct.new(b: [1, 2])).dig(:a, :b, 1)
p({ a: OpenStruct.new(b: 3) }.dig(:a, :b))
