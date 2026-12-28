# A send by a run-time name on any value has an arm for every name the
# program could mean: a switch of hundreds, whose longer arms are functions
# of their own (dsend_split_arms). Each arm answers as in place: the value,
# the block it is given, an error with its line, the locals beside it.
class Acc
  attr_accessor :total
  def initialize(t) = @total = t
  def add(x, y = 1) = @total += x * y
  def each_part(n)
    i = 0
    while i < n
      yield i, @total
      i += 1
    end
    :parts
  end
  def +(o) = Acc.new(@total + (Acc === o ? o.total : o))
  def [](i) = "#{@total}@#{i}"
  def fail_with(m) = raise(ArgumentError, m)
  def inspect = "#<Acc #{@total}>"
  def to_s = "acc #{@total}"
end
class Sub < Acc
  def add(x, y = 2) = super(x, y) + 100
  def method_missing(n, *a, &b) = n.to_s.start_with?("ask") ? [n, a, b&.call(1)] : super
  def respond_to_missing?(n, p = false) = n.to_s.start_with?("ask")
end

def call0(r, m) = r.__send__(m)
def call1(r, m, a) = r.__send__(m, a)
def call2(r, m, a, b) = r.__send__(m, a, b)
def calls(r, m, *a, &b) = r.__send__(m, *a, &b)
def bound(r, m) = r.method(m)

def copy(v) = v.frozen? ? v : v.dup

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue StandardError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

values = [Acc.new(3), Sub.new(4), [5, 3, 9], { a: 1, "b" => 2 }, "text".dup, :sym, 7, 2.5, 2**70, nil, true, 1..4]
names0 = %w[size length first last sort min max sum to_a to_s inspect total keys values upcase succ abs floor
            reverse class nil? hash_no ask_me freeze to_sym even? odd? to_f]
names0.each do |n|
  next if n == "inspect"
  values.each do |v|
    next if n == "size" && v == 7   # (the size of a machine word)
    try("#{n} #{v.inspect}") { call0(copy(v), n.to_sym) }
  end
end
[[:+, 1], [:<<, "x"], [:[], 1], [:add, 5], [:fail_with, "no"], [:include?, 3], [:==, 7], [:<=>, 7], [:ask_it, 1],
 [:concat, "z"], [:push, 4], [:fetch, :a], [:first, 2], [:join, "-"], [:delete, "b"], [:dig, :a], [:*, 2], [:**, 2],
 [:divmod, 2], [:start_with?, "te"], [:index, "x"], [:is_a?, Integer], [:respond_to?, :add]].each do |n, a|
  values.each do |v|
    w = copy(v)
    try("#{n} #{v.inspect} #{a.inspect}") { r = call1(w, n, a); [r, w] }
  end
end
values.each do |v|
  w = copy(v)
  try("add2 #{v.inspect}") { call2(w, :add, 2, 3) }
  try("each_part #{v.inspect}") { got = []; [calls(w, :each_part, 2) { |i, t| got << i << t }, got] }
  try("map #{v.inspect}") { calls(w, :map) { |x| [x] } }
  try("each_with_object #{v.inspect}") { calls(w, :each_with_object, []) { |x, m| m << x } }
  try("inject #{v.inspect}") { calls(w, :inject, 10) { |m, x| break m if x == 3; m + x } }
  try("then #{v.inspect}") { calls(w, :then) { |x| next :nxt if x == 7; x.nil? } }
  try("bound #{v.inspect}") { m = bound(w, :to_s); [m.name, m.call] }
end
puts (0...200).sum { |i| call1(i.even? ? Acc.new(i) : [i], i.even? ? :add : :first, 1).then { |x| x.is_a?(Array) ? x[0] : x } }
