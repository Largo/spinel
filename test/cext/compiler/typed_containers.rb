require_relative 'typed_containers'

class Sum
  def total(*all) = all.sum
end
def raised
  yield
rescue StandardError => e
  p [e.class, e.message]
end

p CextTyped.answer { [1, 2, 3] }
p CextTyped.answer { %w[a b] }
p CextTyped.answer { [1.5, 2.5] }
p CextTyped.answer { %i[x y z] }
p CextTyped.answer { [] }
p CextTyped.inner([[1], [2, 3]])
p CextTyped.inner([["a"], ["b", "c"]])
p CextTyped.inner([1, 2, 3, 4, 5].each_slice(2).to_a)
[1, 2, 3, 4].each_slice(2) { |pair| p CextTyped.inner([pair]) }

held = [10, 20]
p CextTyped.change(7) { held }
p held
words = %w[one two]
p CextTyped.change("w") { words }
p words
p CextTyped.change(0.5) { [1.5, 2.5] }
p CextTyped.change(:s) { %i[a b] }
p CextTyped.drop(2) { [1, 2, 3, 2] }
p CextTyped.drop(9) { [1, 2] }
p CextTyped.drop("b") { %w[a b c b] }
p CextTyped.drop(9) { [1, 2].freeze }
p CextTyped.drop(2.0) { [1, 2] }
p CextTyped.drop(2.0) { [1, 2, nil] }
# (the == of an object that is an item collects while the String it took out is in neither place)
class Named
  def to_str = "aa"
  def ==(other)
    GC.start
    $made = "z" * 2
    other == "aa"
  end
end
p CextTyped.drop(Named.new) { %w[a b].map { |t| t * 2 } }
p CextTyped.drop(Named.new) { %w[b a c a d].map { |t| t * 2 } }
p CextTyped.pop { [1, 2] }
p CextTyped.pop { [1].drop(1) }
p CextTyped.applied(Sum.new) { [1, 2, 3] }
raised { CextTyped.too_low { [1, 2] } }
raised { CextTyped.too_low { [1].drop(1) } }
raised { CextTyped.push(1) { [1, 2].freeze } }
raised { CextTyped.pop { %w[a].freeze } }
raised { CextTyped.drop(1) { [1, 2].freeze } }

counts = {"a" => 1}
p CextTyped.set("b", 2) { counts }
p counts
p CextTyped.set("k", "v") { {"a" => "b"} }
p CextTyped.set(:k, 2) { {a: 1} }
p CextTyped.set(3, 4) { {1 => 2} }
p CextTyped.clear { counts }
p counts
raised { CextTyped.set("b", 2) { {"a" => 1}.freeze } }
raised { CextTyped.clear { {a: 1}.freeze } }
