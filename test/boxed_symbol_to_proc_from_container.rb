# A Symbol that a builtin put into a container beside other values answers
# to_proc when it is read back: Array.new, Array(), `*`, fill, a Hash's default
# and the like. to_proc of a boxed value looks for the Symbols that can reach it
# in the source, and raised NoMethodError for those that came by such a call.
def t(l)
  r = yield
  puts "#{l}: #{r.inspect}"
rescue StandardError => e
  puts "#{l}: #{e.class}: #{e.message}"
end
OTHER = ARGV.empty? ? 1 : :zork

$g = Array.new(3, :upcase)
$g << 1
t("Array.new, global") { $g[1].to_proc.call("q") }
t("Array.new, map") { $g.first(3).map(&:to_proc).size }
t("Array.new, block") { a3 = Array.new(2) { |i| i == 0 ? 1 : :upcase }; a3[1].to_proc.call("q") }
t("Array() of either") { v = OTHER == 1 ? :upcase : 2; Array(v)[0].to_proc.call("q") }
t("*") { a5 = [:upcase] * 3; a5 << 1; a5[2].to_proc.call("q") }
t("fill") { a6 = [1, 2]; a6.fill(:upcase); a6[1].to_proc.call("q") }
t("unshift, value") { a7 = [1].unshift(:upcase); a7[0].to_proc.call("q") }
t("push, splat") { a8 = [1]; b8 = [:upcase]; a8.push(*b8); a8[1].to_proc.call("q") }
t("map!") { a9 = [1, 2]; a9.map! { |i| i == 1 ? :upcase : i }; a9[0].to_proc.call("q") }
t("cycle") { a10 = [:upcase, :reverse, 1]; a10.cycle.first(4).values_at(1, 3).map(&:to_proc).map { |pr| pr.call("ab") } }
t("product") { a11 = [:upcase, 1]; a11.product([2])[0][0].to_proc.call("q") }
# the others have none
t("Integer") { a12 = Array.new(2, :upcase); a12 << 1; a12[2].to_proc }
t("nil") { a13 = Array.new(2, :upcase); a13 << nil; a13[2].to_proc }
