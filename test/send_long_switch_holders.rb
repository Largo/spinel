# A send of a run-time name to a Hash an instance variable holds, whose switch has an arm for each method of Hash: the
# long arms are functions of their own, those that read self and the ones that hold a value in a local of the
# compiler's (the receiver of `update`, the elements a forwarded block is given).
class Object
  def as_json(*args) = [:json, self, *args]
end

class Attributes
  def initialize(h) = @attrs = h

  def inspect = "#<Attributes>"

  def method_missing(m, *args, &block)
    return @attrs[m.to_sym] if @attrs.has_key?(m.to_sym)
    @attrs.send(m, *args, &block)
  end

  def respond_to_missing?(m, all = false) = true

  def guarded(m, *args, &block)
    tries = 0
    begin
      tries += 1
      @attrs.send(m, *args, &block)
    rescue ArgumentError, TypeError, KeyError => e
      return [e.class, tries] if tries > 1
      args = args.map(&:to_s)
      retry
    ensure
      @last = m
    end
  end
  attr_reader :last
end

def show(name)
  p [name, yield]
rescue NoMethodError, FrozenError, StopIteration, ArgumentError, KeyError, TypeError => e
  p [name, e.class]
end

def fresh = Attributes.new({ "a" => 1, "b" => 2, "c" => nil })

plain = %w[keys values size length empty? to_a to_h invert compact sort first min max sum count entries inspect hash clear
           rehash compact! dup clone flatten sort_by group_by each_entry any? none? all? one? as_json frozen? freeze]
plain.each do |name|
  next if name == "hash" || name == "sum"
  show(name) do
    v = fresh.public_send(name)
    v.is_a?(Enumerator) ? v.size : v
  end
end

[["fetch", "a"], ["fetch", "x", 5], ["fetch", "x"], ["key?", "b"], ["value?", 2], ["key", 2], ["dig", "a"], ["values_at", "a", "x"],
 ["fetch_values", "a", "b"], ["slice", "a", "x"], ["except", "a"], ["delete", "a"], ["delete", "x"], ["store", "d", 4], ["[]=", "a", 9],
 ["merge", { "z" => 0 }], ["merge!", { "a" => 7 }, { "y" => 8 }], ["update", { "a" => 6 }], ["replace", { "q" => 1 }],
 ["assoc", "b"], ["rassoc", 2], ["default=", 3], ["first", 2], ["each_slice", 2], ["each_cons", 2], ["zip", [1, 2, 3]],
 ["include?", "c"], ["member?", "n"], ["as_json", 1, 2], ["no_such_method", 1]].each do |name, *args|
  a = fresh
  show(name) do
    v = a.public_send(name, *args)
    [v.is_a?(Enumerator) ? v.to_a : v, a.keys]
  end
end

a = fresh
seen = []
show("each_with_index") { a.each_with_index { |(k, v), i| seen << [k, v, i] }.size }
show("each_with_object") { a.each_with_object([]) { |(k, v), all| all << k << v } }
show("map") { a.map { |k, v| [v, k] } }
show("filter_map") { a.filter_map { |k, v| k if v } }
show("select") { a.select { |k, v| v } }
show("partition") { a.partition { |k, v| v.nil? } }
show("group_by") { a.group_by { |k, v| v.class } }
show("find") { a.find { |k, v| v == 2 } }
show("transform_values") { a.transform_values { |v| v.to_s } }
show("transform_keys") { a.transform_keys { |k| k.to_sym } }
show("merge") { a.merge({ "a" => 5 }) { |k, x, y| [k, x, y] } }
show("update") { a.update({ "a" => 5, "n" => 6 }) { |k, x, y| [k, x, y] } }
show("fetch") { a.fetch("nope") { |k| k * 2 } }
show("delete") { a.delete("nope") { |k| k * 3 } }
show("delete_if") { a.delete_if { |k, v| v.nil? } }
show("reject!") { a.reject! { |k, v| v == 100 } }
p seen, a.to_a

# (the block leaves the arm: a raise, a break, a throw, with the holders of the arm's own still in use)
a = fresh
show("raise") { a.map { |k, v| raise KeyError, k if v == 2; v } }
p a.each { |k, v| break k if v == 2 }
p(catch(:out) { a.each_with_index { |(k, _), i| throw :out, [k, i] if i == 1 } })
p a.guarded("fetch", :a), a.last, a.guarded("fetch", :none), a.guarded("merge", 3) { 1 }, a.guarded("keys")
p a.guarded("update", { "a" => 10 }) { |k, old, new| [k, old, new] }, a.guarded("each_slice", "2")
