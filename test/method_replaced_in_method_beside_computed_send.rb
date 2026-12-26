# A method whose class_eval replaces methods of another class, in a program
# whose computed sends the compiler cannot follow: a call ahead of it takes
# the class's own method still, a call after it the new one.
require "json"

# reads a method its module gives itself further down
module Conf
  class Reader
    def read(h) = h[Conf.key]
  end
  def self.key = "k"
end

class Made
  def initialize(h) = @h = h
  def self.json_create(h) = new(h)
end

class Box
  def initialize(v) = @v = v
  def show(style = nil) = "box #{@v}"
  def self.make(v, o = nil) = new(v)
end

def patch
  JSON.module_eval do
    def self.generate(x, o = nil) = "patched #{x.size}"
    def self.parse(x, o = nil) = "patched parse"
    def self.parse!(x, o = nil) = [x, "patched"]
    def self.create_id = "made"
  end
  Conf.module_eval do
    def self.key = "late"
  end
  Box.class_eval do
    def show(style = nil) = "BOX #{@v}"
    def self.make(v, o = nil) = new(v * 2)
  end
end

class Caller
  def add(a, b) = a + b
  def any(name, *args) = __send__(name, *args)
end

def report
  p JSON.generate([1, nil]), JSON.parse("[1]")
  p Box.make(3).show, Box.make(4, 1).show(:wide)
  p [Box.new(5)].map(&:show)
  p Conf::Reader.new.read({"k" => 1, "late" => 2})
  p JSON.create_id, JSON.unsafe_load('{"json_class":"Made"}').class, JSON.unsafe_load('{"made":"Made"}').class
end

def try(name)
  puts "#{name}: #{yield.inspect}"
end

p JSON.generate([1])
try("map") { JSON.parse!("[1, NaN]").map(&:to_s) }
try("rescue") { JSON.parse("[1,") rescue $!.class }
p Caller.new.any(ARGV[0] || :add, 1, 2)
report
patch
report
try("map") { JSON.parse!("[1, NaN]").map(&:to_s) }
