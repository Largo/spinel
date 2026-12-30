# A Symbol that a Hash's default, a block's value or a constant's `<<` put
# beside other values answers to_proc when it is read back, as does one that a
# *rest, a pattern or a loop's break hands over.
def t(l)
  r = yield
  puts "#{l}: #{r.inspect}"
rescue StandardError => e
  puts "#{l}: #{e.class}: #{e.message}"
end
OTHER = ARGV.empty? ? 1 : :zork

t("Hash.new") { h1 = Hash.new(:upcase); h1[1] = 2; s1 = h1[5]; s1.to_proc.call("q") }
t("Hash.new, block") { h2 = Hash.new { |hh, k| hh[k] = k == 5 ? :upcase : 2 }; h2[1]; s2 = h2[5]; s2.to_proc.call("q") }
t("transform_values") { h3 = { 1 => 2, 3 => 4 }; s3 = h3.transform_values { |v| v == 2 ? :upcase : v }[1]; s3.to_proc.call("q") }
t("invert") { h4 = { upcase: 1, "k" => 2 }; s4 = h4.invert[1]; s4.to_proc.call("q") }
t("to_h of pairs") { a5 = [[1, :upcase], [2, 3]]; s5 = a5.to_h[1]; s5.to_proc.call("q") }
t("inject") { a6 = [1, :upcase]; s6 = a6.inject { |m, x| x }; s6.to_proc.call("q") }
t("each_with_object") { a7 = [1, :upcase]; s7 = a7.each_with_object([]) { |x, m| m << x }[1]; s7.to_proc.call("q") }
t("flatten") { a8 = [1, [2, [:upcase]]]; s8 = a8.flatten[2]; s8.to_proc.call("q") }
t("group_by") { a9 = [1, :upcase]; s9 = a9.group_by { |x| x == 1 }[false][0]; s9.to_proc.call("q") }
t("next of each") { e10 = [:upcase, 1].each; s10 = e10.next; s10.to_proc.call("q") }

class Holder
  KINDS = [1]
  KINDS << :upcase
  def self.const = (k = KINDS[1]; k.to_proc.call("q"))
end
t("constant") { Holder.const }
def rest(*r) = (x = r[0]; x.to_proc)
def opts(**o) = (x = o[:by]; x.to_proc)
t("*rest") { rest(:upcase, 1).call("q") }
t("**opts") { opts(by: :upcase, n: 1).call("q") }
t("pattern") { a14 = [1, :upcase]; case a14; in [_, s] then s.to_proc.call("q"); end }
t("break") { x15 = while true; break(OTHER == 1 ? :upcase : 2); end; x15.to_proc.call("q") }
