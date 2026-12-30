# A Range of small immutable objects as the only place their to_int is asked.
class I; def initialize(i) = @i = i; def to_int = @i; def <=>(o) = to_int <=> o.to_int; end
p [1, 2, 3][I.new(0)..I.new(1)]
