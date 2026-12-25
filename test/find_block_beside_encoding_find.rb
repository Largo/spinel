# `x.find { ... }` on a value that may be any class is Enumerable#find: the
# builtin class method of the name, Encoding.find, takes a name.
require "find"

def pick(m, w) = m.find { |x| x == w }
VALUES = [Find, String, %w[a b], { k: 1 }, 1..5]
p pick(VALUES[ARGV.size + 2], "b")
p pick(VALUES[ARGV.size + 3], [:k, 1])
p pick(VALUES[ARGV.size + 4], 3)
begin
  pick(VALUES[ARGV.size + 1], "b")
rescue NoMethodError => e
  puts e.message
end

def by_name(m, n) = m.find(n)
p by_name([Encoding, Find][ARGV.size], "utf-8")

class Nodes
  def initialize(nodes) = @nodes = nodes
  def find(&block) = @nodes.find(&block)
end
p Nodes.new(VALUES[ARGV.size + 2]).find { |x| x > "a" }
p Nodes.new([[1], [2, 3]]).find { |x| x.size == 2 }
