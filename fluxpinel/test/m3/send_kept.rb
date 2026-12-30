# send, __send__ and public_send of builtin values: what is called, its block, its place in the backtrace.
# frozen_string_literal: false
def t
  r = yield
  p r
rescue Exception => e
  puts "#{e.class}: #{e.message.lines.first} | #{e.backtrace.map { |l| l[/in .*/] }.join(' ')}"
end
a = [3, 1, 2]
3.times do
  t { a.send(:first) }
  t { a.send("first", 2) }
  t { a.public_send(:first, "x") }
  t { a.__send__(:each) { |v| break v } }
  t { a.send(:each_slice, 2) { |v| raise "s" } }
  t { a.public_send(:map) { |v| v + 1 } }
  t { a.public_send(:map) { |v| raise "m" } }
  t { a.send(:map, &:to_s) }
  t { 5.send(:puts, 1) }
  t { 5.public_send(:puts, 1) }
  t { 5.public_send(:nope) }
  t { 5.send(:nope, 1) }
  t { 5.send(:+, 3) }
  t { 5.send(:+, nil) }
  t { "ab".dup.send(:upcase!) }
  t { "ab".send(:[], 0, 1) }
  t { "ab".send(:gsub, /a/) { $&.upcase } }
  t { ["ab".send(:=~, /b/), $~] }
  t { ["ab".send(:match, /(b)/), $~, $1] }
  t { ["xbz".send(:scan, /b/) { |x| $~ }, $~ && $~[0]] }
  t { a.send(:send, :last) }
  t { a.send(:public_send, :last, 2) }
  t { a.send(nil) }
  t { a.send(3) }
  t { a.send(:tap) { |x| x.size } }
  t { a.send(:then) { |x| x.size } }
  t { a.send(:instance_eval) { size } }
  t { a.send(:instance_variable_set, :@q, 1) }
  t { a.send(:inject, :+) }
  t { a.send(:sort_by) { |x| -x } }
  t { a.send(:values_at, 0, 1, 2) }
  t { a.send(:each_with_object, []) { |x, m| m << x } }
  t { { a: 1 }.send(:each) { |k, v| p [k, v] } }
  t { { a: 1 }.send(:fetch, :b) { |k| k } }
  t { { a: 1 }.send(:fetch, :b) }
  t { (1..4).send(:each_cons, 2) { |x| p x } }
  t { nil.send(:to_a) }
  t { :a.send(:to_proc).call("x") }
  t { 1.5.send(:round, half: :even) }
  t { "a".send(:encode, "UTF-16LE", invalid: :replace) }
  t { a.send(:sum) { |x| x * 2.0 } }
  t { 3.send(:times) { |i| next i } }
  t { a.send(:respond_to?, :puts, true) }
  t { [a.send(:block_given?), a.send(:frozen?)] }
  t { a.send(:local_variables) }
  t { [1].send(:binding).class }
  t { a.send(:method, :first).call }
  t { a.send(:method_missing, :zork) }
  t { a.send(:initialize_copy, [9, 8]) }
  a = [3, 1, 2]
end
class Integer
  def twice(k = 2) = self * k
  private def hid = 7
end
class Array
  def second = self[1]
  def each2 = each { |x| yield x }
end
2.times do
  t { 4.send(:twice) }
  t { 4.public_send(:twice, 3) }
  t { 4.send(:hid) }
  t { 4.public_send(:hid) }
  t { a.send(:second) }
end
def top(x = 1) = [self, x]
t { 4.send(:top) }
t { 4.public_send(:top, 5) }
class Array
  def send(x) = [:mine, x]
end
t { a.send(:first) }
t { a.__send__(:first) }
class Array
  remove_method :send
end
t { a.send(:first) }
class String
  def method_missing(n, *a, &b) = [n, a]
  def respond_to_missing?(*) = true
end
t { "x".send(:zork, 1) }
t { "x".public_send(:zork, 1) { } }
# loops that a send reaches, with a block that is hot
b = (1..60).to_a
%i[each map collect select filter reject any? all? each_with_index].each do |m|
  n = 0
  t { b.send(m) { |v| n += 1; raise "x" if n == 50; m == :all? || m == :reject } }
end
c = proc { |v| raise "y" if v == 55; v }
2.times { %i[map collect each filter select].each { |m| t { b.send(m, &c) } } }
t { %w[each map collect].map { |m| b.public_send(m.dup) { |v| v + 1 }.sum } }
t { 60.send(:times) { |i| break i if i == 40 } }
t { 3.send(:upto, 90) { |i| break i * 2 if i == 70 } }
t { 90.send(:downto, 1) { |i| break i * 3 if i == 20 } }
def early(b) = b.send(:each) { |v| return v if v > 40 }
t { early(b) }
