# rand(object) asks the object for to_int
class A; def to_int = 3; end
xs = [A.new, 5]
p xs.map { |x| rand(x).class }, rand(A.new).between?(0, 2), Random.new(3).rand(xs[0]).class
begin; rand([Object.new, 1][0]); rescue TypeError => e; p e.message; end
