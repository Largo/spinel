require_relative "text_numbers"

["7f1g", "777", "0x1f", "", "zz-", "8", "ffffffffffffffffffff"].each { |s| p TextNumbers.digits(s) }
["1.5", "-2.5e3x", "0x1p4", ".5", "", "abc", "1e400", "1_0", "3.14159265358979323846"].each { |s| p TextNumbers.strtod(s) }
["nan", "inf", "-infinity", " +NaN", "-", "- 1", ".", "-.5", "\t+7e2 ", "0x1p4"].each { |s| p TextNumbers.strtod(s), TextNumbers.plain_strtod(s) }
p TextNumbers.upper_hex(0x0a), TextNumbers.upper_hex(255)

BIG = "99999999999999999999"
[["12", 10], [BIG, 10], ["-#{BIG}", 10], ["  #{BIG} ", 10], ["0x#{"f" * 20}", 16], ["#{"F" * 20}", 16], ["1" * 70, 2], ["9_223_372_036_854_775_808", 10], ["-9223372036854775808", 10], ["zz" * 10, 36]].each do |s, base|
  p TextNumbers.inum(s, base, false), TextNumbers.inum(s, base, true)
end
["#{BIG}x", "#{BIG}__1", "1#{BIG}_"].each do |s|
  p TextNumbers.inum(s, 10, false)
  begin
    p TextNumbers.inum(s, 10, true)
  rescue ArgumentError => e
    p e.message
  end
end
p TextNumbers.inum2("170141183460469231731687303715884105728") == 1 << 127, TextNumbers.inum2("")
p TextNumbers.converted(12), TextNumbers.converted([1, :b]), TextNumbers.converted(1..3), TextNumbers.converted(nil)
p TextNumbers.toggles
