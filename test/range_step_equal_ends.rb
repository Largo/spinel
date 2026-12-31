# A Range whose ends are the same answers its begin once, whatever the step:
# true and false have an order with themselves alone.
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end
t("true") { (true..true).step(1).to_a }
t("false") { (false..false).step(1).to_a }
t("exclusive") { (true...true).step(1).to_a }
t("any step") { [(true..true).step(2).to_a, (true..true).step(0).to_a, (true..true).step("a").to_a] }
t("block") { a = []; (true..true).step(1) { |x| a << x }; a }
t("exclusive block") { a = []; (true...true).step(1) { |x| a << x }; a }
t("%") { ((true..true) % 1).to_a }
t("next") { (true..true).step(1).next }
t("map") { (false..false).step(1).map { |x| !x } }
t("inspect") { (true..true).step(1) }
t("no step") { (true..true).step }
class Even; def <=>(o) = 0; end
t("Even") { (Even.new..Even.new).step(1).to_a.size }
t("Array") { ([1]..[1]).step([2]).to_a }
t("Symbol") { (:a..:a).step(1).to_a }
t("local") { r = (true..true); r.step(1).to_a }
t("boxed") { r = [(true..true), 1][0]; r.step(1).to_a }
t("boxed block") { r = [(true..true), 1][0]; a = []; r.step(1) { |x| a << x }; a }
t("boxed, no step") { r = [(true..true), 1][0]; r.step }
Row = Struct.new(:r)
t("Struct member") { Row.new(true..true).r.step(1).to_a }
t("overlap?") { [(true..true).overlap?(true..true), (true...true).overlap?(true..true), (true..true).overlap?(false..false)] }
t("cover?") { [(true..true).cover?(true), (true..true).cover?(false), (true..true) === true] }
t("min and max") { [(true..true).min, (true..true).max, (true...true).min] }
