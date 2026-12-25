require_relative 'argument_lifetime'

3.times do |i|
  text = "text #{i}" * 3
  p CextLifetime.keep(1, text) { |v| text = nil; v.inspect }
  list = [i, "inner #{i}"]
  block = proc { |v| list = block = nil; v.inspect }
  p CextLifetime.keep(:first, list, &block)
  big = 2**70 + i
  p CextLifetime.keep(1.5, big) { |v| big = 0; v.to_s }
  # nothing here but the block is the collector's
  p CextLifetime.keep(nil, 7) { |v| [v, "made #{i}"].inspect }
  name = "refused #{i}"
  begin
    CextLifetime.refuse(name) { name = nil }
  rescue ArgumentError => e
    p e.message
  end
end
