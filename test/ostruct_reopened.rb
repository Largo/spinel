# A program that reopens OpenStruct: its methods are there on every one, from
# the class body, from a class_eval, and from one in a method once it ran.
require "ostruct"

class OpenStruct
  def names = to_h.keys
  def self.of(*names) = new(names.to_h { |n| [n, n.to_s] })
end

OpenStruct.class_eval do
  def as_doc(*) = {"t" => table}
end

def layer
  OpenStruct.class_eval do
    def late = [:late, names]
    def self.from_doc(h) = new(h["t"] || h[:t])
  end
end

class Point < OpenStruct
  def sum = x + y
end

def try
  p yield
rescue NoMethodError, NameError, ArgumentError, FrozenError => e
  puts "#{e.class}: #{e.message}"
end

os = OpenStruct.new(a: 1, "b" => [2])
try { os.names }
try { os.as_doc }
try { OpenStruct.of(:x, :y) }
try { os.late }
try { OpenStruct.from_doc({"t" => {z: 1}}) }
layer
try { os.late }
try { OpenStruct.from_doc({"t" => {z: 1}}) }
try { Point.new(x: 1, y: 2).sum }
try { Point.new(x: 1).as_doc }
try { Point.superclass }

# the rest of the class
try { [os.a, os[:b], os["a"], os.missing, os.respond_to?(:a), os.respond_to?(:c)] }
os.c = 3
os[:d] = nil
try { os }
try { os.to_h { |k, v| [k.to_s, v] } }
try { os.each_pair.to_a }
try { os.dig(:b, 0) }
try { os.delete_field(:c) }
try { os.delete_field(:nope) }
try { os.delete_field(:nope) { :none } }
try { os == OpenStruct.new(a: 1, b: [2], d: nil) }
try { [os.eql?(OpenStruct.new), os != OpenStruct.new, os == 1, os.hash == os.dup.hash] }
other = os.dup
other.a = 9
try { [os.a, other.a] }
try { [os.class, os.is_a?(OpenStruct), OpenStruct === other, OpenStruct === 1, os.instance_of?(OpenStruct)] }
try { os.freeze.a = 4 }
try { [OpenStruct.new(name: "n", size: 2).size, OpenStruct.new.to_h] }
os2 = OpenStruct.new(k: 1)
os2.k += 1
os2.self = os2
try { os2 }
list = [os2, 1, nil, OpenStruct.new(k: 5)]
try { list.map { |v| v.is_a?(OpenStruct) ? v.k : v } }
case list.last
when OpenStruct then puts "an OpenStruct"
end
