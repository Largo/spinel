require_relative "integer_receivers"
BIG = 18_446_744_073_709_551_616
p BIG.digit_text, BIG.big?, BIG.pair(1), 5.pair(2), 5.big?, 5.digit_text("!")
[1, BIG, "text"].each { |v| p v.big? }
[1, BIG, -BIG].each { |v| p v.digit_text, v.digit_text("."), v.pair(3), v.pair(BIG) }
begin
  [BIG, 1][0].pair
rescue ArgumentError => e
  p e.message
end
