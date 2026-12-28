require_relative 'open_ids'

p OpenIds.chained(12), OpenIds.passed("abc"), OpenIds.sent("ABC"), OpenIds.answered("aBc")
p OpenIds.of_const([1, 2, 3]), OpenIds.of_register([1, 2, 3]), OpenIds.of_old([3, 1, 2])
p OpenIds.pairs.to_a, OpenIds.letters("abc").to_a, OpenIds.letters("de").with_index.to_a

class Lists
  def listed(a, b, c, d, e, k: 1) = [a, b, c, d, e, k]
end
class Rests
  attr_reader :all
  def initialize(*all, **named)
    @all = [all, named]
  end
  def listed(*all, **named) = [all, named]
end
p OpenIds.keywords(Lists.new, 1, 2, 3, 4, 5, {k: 9})
p OpenIds.keywords(Rests.new, 1, "2", nil, 4.5, :five, [6], {k: 9, "s" => 1})
p OpenIds.keywords(Rests.new, {k: 1}), OpenIds.keywords(Rests.new, 1, {k: 1})
p OpenIds.made(Rests, 1, 2, 3, 4, 5, 6, {k: 7}).all, OpenIds.made(Rests, {}).all
begin
  OpenIds.keywords(Lists.new, 1, 2, 3, 4, 5, {other: 9})
rescue ArgumentError => e
  puts e.message
end
begin
  OpenIds.keywords(Lists.new, 1, 2, 3, 4, 5, 6, {k: 9})
rescue ArgumentError => e
  puts e.message
end
