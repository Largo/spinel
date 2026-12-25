# The kept answers of nil?, class, is_a?, equal?, respond_to?, empty? and key? on values of the
# builtin classes, their subclasses and classes themselves, and what changes them.
class Words < Array; end
class Table < Hash; end
class Name < String; end
class Fib < Fiber; end
module Loud; end

VALUES = [1, 1.5, :a, nil, true, false, "s", [1], { a: 1 }, Words[1], Table[:a, 1], Name.new("n"), Words.new,
          Table.new, Name.new, String, Words, Comparable, Loud, Fiber, Class]

def ask(v)
  [v.nil?, v.class, v.is_a?(Array), v.kind_of?(Comparable), v.instance_of?(String), v.itself.equal?(v),
   v.respond_to?(:upcase), v.respond_to?(:each), v.respond_to?(:shout), v.respond_to?("new"), v.respond_to?(:puts)]
end

def show
  VALUES.each { |v| p [v, *ask(v)] }
end

show
puts "-- a method of String and one of Module"
class String; def shout = upcase + "!"; end
class Module; def shout = "module"; end
show
puts "-- respond_to_missing?"
class Name; def respond_to_missing?(n, all) = n == :shiny; end
def Words.respond_to_missing?(n, all) = n == :shiny
2.times { p Name.new("x").respond_to?(:shiny), Words.respond_to?(:shiny), Table.respond_to?(:shiny), "x".respond_to?(:shiny) }
puts "-- respond_to? of the program"
class Table; def respond_to?(n, all = false) = n == :mine || super; end
def Name.respond_to?(n, all = false) = n == :mine || super
2.times { p Table.new.respond_to?(:mine), Table.new.respond_to?(:keys), Name.respond_to?(:mine), Name.respond_to?(:new), Name.respond_to?(:x) }
puts "-- undef"
class Words; undef_method :empty?; undef_method :nil?; end
class << Loud; undef_method :nil?; undef_method :respond_to?; end
[-> { Words.new.empty? }, -> { Words.new.nil? }, -> { Loud.nil? }, -> { Loud.respond_to?(:x) }].each do |l|
  2.times { begin; p l.call; rescue NoMethodError => e; puts e.message[/undefined method '\w+\?'/] || e.message[/undefined method `\w+\?'/].tr("`", "'"); end }
end
puts "-- a singleton method after the call was seen"
def nothing(v) = v.nil?
def none(v) = v.empty?
def has(v, k) = v.respond_to?(k)
a = Name.new("")
b = Name.new("")
p nothing(a), none(a), has(a, :only)
def a.nil? = :own
def a.empty? = :mine
def a.only = 1
p nothing(a), none(a), has(a, :only)
p nothing(b), none(b), has(b, :only)
puts "-- Hash subclass"
t = Table.new { |h, k| "no #{k}" }
t[:a] = nil
t["s"] = 2
def look(t, k) = [t[k], t.key?(k), t.has_key?(k), t.include?(k), t.member?(k)]
[:a, "s", :b, 1].each { |k| p look(t, k) }
class Table; def key?(k) = :own; end
p look(t, :a)
puts "-- Fiber"
def cur = Fiber.current
def same(a, b) = [a == b, a != b, a.equal?(b), a.is_a?(Fiber), a.class, a.nil?]
main = cur
Fiber[:x] = 1
def x = Fiber[:x]
p same(main, cur), x
f = Fib.new { Fiber[:x] = 2; [same(main, cur), cur.class, x, Fiber.respond_to?(:[])] }
p f.resume, x, same(f, main), main == nil, main == 1
def Fiber.current = :mine
def Fiber.[](k) = [:mine, k]
p cur, x, Fiber.respond_to?(:current), Fiber.respond_to?(:nope)
def Fiber.nope = 1
p Fiber.respond_to?(:nope)
puts "-- instances of String subclasses"
class Safe < String
  attr_reader :safe
  def initialize(s = "") = (@safe = true; super)
end
src = +"text"
s = Safe.new(src)
src << "!"
p s, s.safe, s.class, s.encoding.name, Safe.new("\xff".b).encoding.name, Safe.new(Safe.new("a")), Safe.new
begin; Safe.new(1); rescue TypeError => e; puts e.message; end
puts "-- eql? of one instance"
class Odd < String; def eql?(o) = false; end
a = Odd.new("k")
b = Odd.new("k")
def a.eql?(o) = true
def b.eql?(o) = true
p({ a => 1 }.key?(b), [a, b].uniq.size, ([a] & [b]).size)
