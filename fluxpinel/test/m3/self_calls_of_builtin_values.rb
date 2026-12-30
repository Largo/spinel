# A call with no receiver in a method that the program gives to a builtin class: the methods of the value come ahead
# of the functions of Kernel, and a change of the class takes effect at a warm call site.

def err
  r = yield
  "no error: #{r.inspect}"
rescue NameError => e
  "#{e.class} #{e.name}"
rescue Exception => e
  "#{e.class}: #{e.message}"
end

class String
  def s_blank = empty? || size == 0
  def s_all = [length, size, empty?, upcase, to_s.equal?(self), bytesize, start_with?("a"), include?("b"), nil?, is_a?(String), hash == self.hash, instance_of?(String)]
  def s_change = (dup << "x") + (respond_to?(:upcase) ? "y" : "n")
  def s_kernel = [format("%03d", 5), Integer("7"), Array(nil), String(3), block_given?, __method__, catch(:t) { throw :t, 3 }, sprintf("%s", self)]
  def s_miss = no_such_name
  def s_miss2 = no_such_name(1)
  def s_private = hidden
  def s_raise = raise(ArgumentError, "from #{self}")
  def s_each = each_char { |c| return c }
  def s_locals; a = 1; local_variables; end
  def s_sub = sub("a") { |m| m.upcase }
  def s_missing = zork
  private def hidden = [:hidden, size]
end
class Array
  def a_all = [size, length, first, last, empty?, include?(2), sum, map { |x| x + 1 }, select { |x| x > 1 }, frozen?, first(2)]
  def a_push(x) = push(x)
  def a_kernel = [rand(1), Integer("3"), format("%d", first)]
end
class Hash
  def h_all = [size, key?(:a), fetch(:a), empty?, keys, any?, map { |k, v| v }]
  def h_fetch(k) = fetch(k) { |x| [:none, x] }
end
class Integer; def i_all = [zero?, succ, to_s, even?, to_f, respond_to?(:succ), is_a?(Integer), nil?]; end
class Symbol; def y_all = [to_s, size, to_sym, nil?, length]; end
class NilClass; def n_all = [nil?, to_a, to_s, inspect, is_a?(NilClass)]; end
class Float; def f_all = [to_i, nan?, zero?, to_s]; end
class Range; def r_all = [first, last, size, to_a, include?(2)]; end
class Words < String
  def empty? = :own_empty
  def size = [:own, super]
end
class List < Array
  def first(*) = :own_first
end

20.times do |i|
  r = ["abc".s_blank, "".s_blank, "abc".s_all, "abc".s_change, "abc".s_kernel, err { "a".s_miss }, err { "a".s_miss2 }, "ab".s_private, err { "ab".hidden },
       err { "ab".s_raise }, "hey".s_each, "a".s_locals, "abca".s_sub, [1, 2].a_all, [1].a_push(3), [4].a_kernel, { a: 1 }.h_all, { a: 1 }.h_fetch(:z), 3.i_all,
       :ab.y_all, nil.n_all, 2.5.f_all, (1..3).r_all, Words.new("ab").s_blank, Words.new("ab").s_private, List.new([1, 2]).a_all.first(4)]
  r.each { |x| p x } if i == 19
end

puts "-- frozen"
z = [1].freeze
20.times { err { z.a_push(2) } }
p err { z.a_push(2) }.start_with?("FrozenError"), z

puts "-- singleton methods"
s = +"abc"
def s.size = 77
p s.s_private, "abc".s_private
def s.empty? = :single
p s.s_blank, "abc".s_blank

puts "-- a method of Object behind the builtin one"
class Object
  def size = :object_size
  def zork = :object_zork
end
p "abc".s_private, "abc".s_missing, 5.instance_eval { zork }

puts "-- method_missing"
class Integer
  def i_miss = nothing_here
  def method_missing(n, *a) = n == :nothing_here ? [:mm, n, a] : super
  def respond_to_missing?(n, all = false) = n == :nothing_here || super
end
20.times { 3.i_miss }
p 3.i_miss, 3.respond_to?(:nothing_here)

puts "-- redefined"
class String
  alias old_empty? empty?
  def empty? = [:new, old_empty?]
end
p "abc".s_blank, "".s_blank
module Before; def upcase = "before " + super; end
class String; prepend Before; end
p "abc".s_all[3]
class String; private :start_with?; end
p "abc".s_all[6], err { "abc".start_with?("a") }
class String; undef include?; end
p err { "abc".s_all }
class Array; undef sum; end
p err { [1].a_all }

puts "-- refined"
module Ref
  refine Hash do
    def size = :refined
  end
end
class Hash; def before_using = size; end
using Ref
class Hash; def after_using = size; end
20.times { {}.after_using }
p({}.before_using, {}.after_using)

puts "-- the lines of a backtrace"
class Array
  def deep = fetch(9)
  def deeper = map { |x| Integer("z") }
end
def lines
  yield
rescue => e
  e.backtrace.grep(/self_calls/).uniq { |l| l[/:(\d+):/] }.map { |l| l[/:(\d+):/, 1] }.first(4)
end
20.times { lines { [1].deep } }
p lines { [1].deep }, lines { [1].deeper }
