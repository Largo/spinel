# A boxed Symbol answers to_proc also where the program computes the name:
# `value.public_send(name)`, `map(&name)` and `value.method(name)`. The send's
# arm of to_proc knew a Proc, a Method and a Hash alone and raised NoMethodError
# for the Symbol.
def t(l)
  r = yield
  puts "#{l}: #{r.inspect}"
rescue NoMethodError, ArgumentError, NameError => e
  puts "#{l}: #{e.class}: #{e.message}"
end

class Holder
  attr_accessor :value, :name
  def initialize(value, name)
    @value = value
    @name = name
  end
  def own = @value.public_send(@name)
end
class Shout
  def to_proc = ->(s) { "#{s}!" }
  def loud(s = "x") = "loud #{s}"
end

a = [:upcase, "k", 3, nil, ->(x) { "proc #{x}" }, { "q" => "hash" }, Shout.new, "k".method(:+)]
s = :to_proc
str = "to_proc"

t("map size") { a.first(1).map(&s).size }
t("map call") { a.first(1).map(&s)[0].call("q") }
t("public_send") { a[0].public_send(s).call("q") }
t("send") { a[0].send(s).call("q") }
t("__send__") { a[0].__send__(s).call("q") }
t("a String's name") { a[0].public_send(str).call("q") }
t("a made name") { a[0].public_send("to_" + "proc").call("q") }
t("a made Symbol") { a[0].public_send(:"to_#{"proc"}").call("q") }
t("&.") { a[0]&.public_send(s)&.call("q") }
t("nil&.") { a[3]&.public_send(s) }
t("literal") { a[0].method(:to_proc).call.call("q") }
t("method") { a[0].method(s).call.call("q") }
t("a Symbol's method") { :upcase.method(s).call.call("q") }
t("respond_to?") { a.map { |x| x.respond_to?(s) } }

a.each_with_index do |x, i|
  t("each #{i}") { x.public_send(s).call("q") }
end

t("lambda?") { a[0].public_send(s).lambda? }
t("arity") { a[0].public_send(s).arity }
t("parameters") { a[0].public_send(s).parameters }
t("as a block") { %w[a b].map(&a[0].public_send(s)) }
t("yielded") { %w[a b].each_with_object([]) { |x, r| r << a[0].public_send(s).call(x) } }
t("compose") { (a[0].public_send(s) >> :reverse.to_proc).call("ab") }
t("no receiver") { a[0].public_send(s).call }
t("operator") { [:+, 1][0].public_send(s).call(1, 2) }
t("arguments") { [:center, 1][0].public_send(s).call("a", 5, "*") }
t("no such method") { [:foo, 1][0].public_send(s).call(1) }
t("of the program") { [:loud, 1][0].public_send(s).call(Shout.new) }
t("of the program with one") { [:loud, 1][0].public_send(s).call(Shout.new, "y") }
t("each keeps its own") { [:upcase, :reverse, 1].first(2).map(&s).map { |pr| pr.call("ab") } }
t("each keeps its own in a loop") { r = []; [:upcase, :reverse, 1].each { |x| r << x.public_send(s) if x.is_a?(Symbol) }; r.map { |pr| pr.call("ab") } }

t("ivar") { Holder.new(a[0], s).own.call("q") }
t("attr") { h = Holder.new(a[0], s); h.value.public_send(h.name).call("q") }
$value, $name = a[0], s
t("global") { $value.public_send($name).call("q") }
t("captured") { f = ->(x) { a[0].public_send(s).call(x) }; f.call("q") }
t("parameter") { def go(v, n) = v.public_send(n); [go(a[0], s).call("q"), go(:reverse, s).call("ab")] }
t("a name of several") { %i[to_proc to_s size].map { |n| r = a[0].public_send(n); r.is_a?(Proc) ? r.call("q") : r } }
t("hash value") { h = { op: :upcase, n: 1 }; h[:op].public_send(s).call("q") }
a[0].public_send(s)
puts "unused"
