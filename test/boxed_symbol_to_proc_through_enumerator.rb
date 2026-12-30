# A Symbol held as a value of any kind answers to_proc where an Enumerator, a
# slice or a safe navigation hands it on, as it does straight from its Array or
# Hash.
class Holder
  attr_accessor :a
end

def t
  p yield
rescue NoMethodError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

h = { a: 4, "k" => 6 }
h.delete("k")
v = { "x" => :upcase, 1 => "s" }
v.delete(1)
a = [:upcase, "k"]

t { h.each_key.map(&:to_proc).size }
t { h.each_key.map { |k| k.to_proc.call({ a: 1 }) rescue "no a" } }
t { h.keys.each.map(&:to_proc).map(&:class) }
t { v.each_value.map(&:to_proc).map { |f| f.call("m") } }
t { v.values.each.map(&:to_proc).first.call("m") }
t { v.each_value.first.to_proc.call("m") }
t { a.first(1).each_entry.map(&:to_proc)[0].call("m") }
t { a.first(1).each_slice(1).map { |(k)| k.to_proc.call("m") } }
t { a.each_slice(1).first.first.to_proc.call("m") }
t { a.each_cons(2).map { |x, _| x.to_proc.call("m") } }
t { a.partition { |x| x.is_a?(Symbol) }.first.map(&:to_proc)[0].call("m") }
t { a.partition { |x| x.is_a?(Symbol) }.last.map(&:to_proc).size }
t { a[0]&.to_proc.call("m") }
t { a[5]&.to_proc }
t { a[1]&.to_proc }
t { a[5].to_proc }
x = a[0]
t { x&.to_proc.call("m") }
x = a[2]
t { x&.to_proc }

# (straight from the Hash, with the methods a Symbol has)
o = Holder.new
o.a = { a: 4, k: 6 }
o.a = o.a.min_by(1) { 0 }.to_h
t { o.a.transform_keys(&:to_proc).size }
t { o.a.transform_keys(&:length) }
t { o.a.transform_keys(&:size) }
t { o.a.transform_keys(&:succ) }
t { o.a.transform_keys(&:upcase) }
t { o.a.keys.map(&:to_s) }
t { o.a.keys.inject(&:<=>) }
t { o.a.map { |k, _| k <=> :b } }
t { o.a.map { |k, _| k[0] } }
t { o.a.select { |k, _| k.start_with?("a") } }
