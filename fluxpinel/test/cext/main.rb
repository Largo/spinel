require "hello"

puts Hello.greet("Spinel")
puts Hello.shout("Spinel")
p Hello::VERSION
c = Hello::Counter.new(3)
p c.incr, c.incr
p c.map { |x| x * 2 }
p c.first(2)
p c.is_a?(Enumerable), c.class, Hello::Counter.instance_method(:incr).arity
begin
  Hello.boom
rescue ArgumentError => e
  p e.message
end
begin
  Hello.greet(1)
rescue TypeError => e
  p e.message
end
p Hello.index(%w[a b c]) == { "a" => 0, "b" => 1, "c" => 2 }
c.each { |x| break if x > 1; p x }
p Hello.sum([1, 2, 3]), Hello.sum(1..10)
p Hello.try_to_str("s"), Hello.try_to_str(1)
list = []
p Hello.with_ensure(list) { |l| l << :body; :result }
p list
begin
  Hello.with_ensure(list) { raise "in the block" }
rescue => e
  p e.message, list
end
p Hello.big(3), Hello.upcase("abc")
p Hello.features
class PathLike
  def to_str = "/a/b"
end
p Hello.path("x"), Hello.path(PathLike.new)
begin
  Hello.path(nil)
rescue TypeError => e
  p e.message
end
class Sub < Hello::Counter
  def incr = super + 100
end
s = Sub.new(1)
p s.incr, s.count
d = c.dup
p d.class
# the keywords of new reach an initialize written in Ruby
class Keyed < Hello::Counter
  def initialize(start: 0, by: 1) = super(start + by)
end
p Keyed.new(start: 4, by: 2).count
2000.times { Hello::Counter.new(1).incr }
t = Thread.new { Hello.sum([4, 5]) }
p t.value
pid = fork { exit Hello.sum([1, 2]) }
Process.wait(pid)
p $?.exitstatus
p $LOADED_FEATURES.grep(/hello/).map { |f| File.basename(f) }.sort
p require("hello/hello")
