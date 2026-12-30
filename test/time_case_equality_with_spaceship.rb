# Time#=== is Comparable's ==: it asks the operand's own <=> the other way.
class Same; def <=>(o) = 0; end
class After; def <=>(o) = 1; end
class Neither; def <=>(o) = nil; end
class Without; end
class Raises; def <=>(o) = raise("asked"); end
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end
time = Time.at(0)
t("same") { [time === Same.new, time == Same.new, time != Same.new] }
t("after") { [time === After.new, time == After.new] }
t("nil") { [time === Neither.new, time == Neither.new] }
t("without") { [time === Without.new, time == Without.new] }
t("raises") { time === Raises.new }
t("eql?") { [time.eql?(Same.new), time.equal?(Same.new)] }
t("no object") { [time === 0, time === nil, time === "a", time === Time.at(0), time === Time.at(1)] }
t("case") { case Same.new when time then 1 else 2 end }
t("case, after") { case After.new when time then 1 else 2 end }
t("grep") { [Same.new, After.new, 3].grep(time).size }
t("any?") { [After.new, Same.new].any?(time) }

# boxed, and held elsewhere
t("boxed operand") { x = [Same.new, 1][0]; time === x }
t("boxed receiver") { y = [time, 1][0]; y === Same.new }
Pair = Struct.new(:a, :b)
t("Struct members") { q = Pair.new(time, Same.new); q.a === q.b }
class Holder
  attr_accessor :v
  def initialize(v) = @v = v
  def same?(o) = @v === o
end
t("ivar") { Holder.new(time).same?(Same.new) }
class Later < Same; end
t("subclass") { time === Later.new }
