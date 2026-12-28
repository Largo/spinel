# A send by a run-time name whose switch is long has arms in functions of their own (dsend_split_arms). A block given to
# it writes a local that a closure holds too: the store into the old cell is recorded there as in place.
class Acc
  def each_part(n) = n.times { |i| yield i, n }
end
def churn(n)
  a = nil
  n.times { |i| a = ["c#{i}", [i, i.to_s]] }
  a
end
def walk(r, m, a)
  last = nil
  seen = [0]
  get = proc { [last, seen] }
  r.__send__(m, a) do |x, y|
    churn(8000)
    last = [x.to_s * 3, "y#{y}"]
    seen = seen + [x]
    x
  end
  get.call
end
CALLS = [[:+, 1], [:<<, "x"], [:[], 1], [:include?, 3], [:==, 7], [:<=>, 7], [:concat, "z"], [:push, 4], [:fetch, :a],
         [:first, 2], [:join, "-"], [:delete, "b"], [:dig, :a], [:*, 2], [:**, 2], [:divmod, 2], [:start_with?, "te"],
         [:index, "x"], [:is_a?, Integer], [:each_part, 3], [:each_slice, 2], [:step, 9], [:upto, 9], [:inject, 0],
         [:each_with_object, []], [:each_cons, 2], [:gsub, "t"], [:sub, "x"], [:min, 1], [:sum, 1], [:cycle, 2], [:count, 2], [:then, 1]]
if ARGV.size > 3
  CALLS.each { |n, a| [Acc.new, [5, 3, nil], { a: 1, "b" => 2 }, "text", :sym, 7, 2.5, 2**70, nil, 1..4].each { |v| p walk(v, n, a) } }
end
p walk((1..40).to_a, :sum, 0)
p walk((1..40).to_a, :inject, 0)
