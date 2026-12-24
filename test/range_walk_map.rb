# spinel: int64
# map, select and reject over an Integer Range count its elements instead of
# making an Array of them first (sp_range_walk)
p (1..5).map { |x| x * 2 }
p (1...1).map { |x| x }
p (5..1).map { |x| x }
p (0...4).select { |x| x.even? }
p (0..4).reject { |x| x > 2 }
p (0..4).map { |x| x.to_s * 2 }
p (0..3).map { |i| (0..i).map { |j| j.nil? ? 0 : i * j } }
p 5.downto(1).map { |x| x + 1 }
p (1..10).step(3).map { |x| x }
p (1..3).map { |x| x += 1; next nil if x == 3; x }
p (1..4).select { |x| x += 10; x > 11 }
p (1..3).map { |x| lambda { x } }.map(&:call)
p (1..3).map { |x, y| [x, y] }
p (1..3).map { |*r| r }
n = 3
p (n..n + 2).map { |x| Array.new(x) { |k| k.to_s } }
begin; (nil..3).map { |x| x }; rescue => e; p e.class, e.message; end
p (-9223372036854775808..-9223372036854775806).map { |x| x }
p (9223372036854775806..9223372036854775807).map { |x| x.to_s }
p (1..3).map { |x| x = nil if x == 2; x }
p (1..4).select { |x| x = nil if x == 2; x }
p (1..4).reject { |x| x = nil if x == 2; x }
