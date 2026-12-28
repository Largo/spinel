require_relative "integer_packs"

LARGE = 0x0123_4567_89ab_cdef_fedc_ba98_7654_3210_11
NUMBERS = [0, 1, -1, 255, 256, -128, -129, -255, -256, -257, 65_535, 65_536, -65_536, -65_537, 0x0123_4567_89ab_cdef, -0x0123_4567_89ab_cdef,
           9_223_372_036_854_775_807, 9_223_372_036_854_775_808, -9_223_372_036_854_775_808, -9_223_372_036_854_775_809,
           18_446_744_073_709_551_615, 18_446_744_073_709_551_616, -18_446_744_073_709_551_616, -18_446_744_073_709_551_617, LARGE, -LARGE]
def hex(s) = s.unpack1("H*")
NUMBERS.each do |v|
  line = [[1, 1, "Ll"], [2, 1, "Mm"], [1, 2, "Mm"], [2, 4, "Lm"], [2, 4, "Ml"], [1, 8, "Ln"], [3, 8, "Mm"], [20, 1, "Mm"]].map do |words, size, order|
    [order, "#{order}2"].map { |names| sign, bytes = IntegerPacks.pack(v, words, size, names); "#{sign}:#{hex(bytes)}" }.join(" ")
  end
  puts "#{v}: #{line.join(", ")} #{IntegerPacks.sizes(v)}"
  back = [["Mm", 1], ["Ll", 1], ["Lm", 4], ["Mn", 8]].map do |order, size|
    plain = IntegerPacks.unpack(IntegerPacks.pack(v, 40 / size, size, order)[1], size, v < 0 ? "#{order}-" : order)
    signed = IntegerPacks.unpack(IntegerPacks.pack(v, 40 / size, size, "#{order}2")[1], size, "#{order}2")
    [plain == v, signed == v]
  end
  p back
end
p IntegerPacks.pack(3.7, 1, 2, "Mm")
["", "M", "m", "MLm", "Mml"].each do |names|
  p IntegerPacks.pack(5, 2, 2, names)
rescue ArgumentError => e
  p e.message
end
begin
  p IntegerPacks.pack("x", 1, 2, "Mm")
rescue TypeError => e
  p e.message
end
