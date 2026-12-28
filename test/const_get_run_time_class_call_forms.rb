# the ways a call reaches the lookup
module Outer
  LIMIT = 10
  class Node
    KIND = "node"
    def kind = self.class.const_get("KIND".dup)
    def self.kind(name) = const_get(name)
    def fetch(name, inherit = true) = self.class.const_get(name, inherit)
  end
  class Leaf < Node; KIND = "leaf"; end
end
n = 0
order = []
pick = ->(m) { order << :recv; m }
name = -> { order << :name; "LIMIT" }
flag = -> { order << :flag; n += 1; n.odd? }
p pick.(Outer).const_get(name.())
p pick.(Outer).const_get(name.(), flag.())
p pick.(Outer).const_defined?(name.(), flag.())
begin
  pick.(Object).const_get(name.(), flag.())
rescue NameError => e
  p e.message
end
p order
p Outer::Node.new.kind, Outer::Leaf.new.kind, Outer::Leaf.kind("KIND"), Outer::Node.kind(:KIND)
p Outer::Leaf.new.fetch("KIND", false), Outer::Leaf.new.fetch("KIND")
begin
  Outer::Leaf.new.fetch("LIMIT")
rescue NameError => e
  p e.message, e.receiver
end
mod = ARGV.empty? ? Outer : nil
p mod&.const_get("LIMIT".dup)
[Outer, nil].each { |x| p x&.const_get("LIMIT".dup) }
none = ARGV.empty? ? nil : Outer
p none&.const_get("LIMIT".dup)
p none&.const_defined?("LIMIT".dup)
[Outer, nil].each { |x| p x&.const_defined?("LIMIT".dup) }
def arg = (puts "asked"; "LIMIT")
[Outer, nil].each { |x| p x&.const_get(arg, true) }
p [Outer].map { |m| m.send(:const_get, "LIMIT".dup) }
p [Outer].map { |m| m.public_send(:const_get, :LIMIT.to_proc ? "LIMIT".dup : "") }
def walk(path)
  m = Object
  path.split("::").each { |s| m = m.const_get(s) }
  m
end
p walk("Outer::Leaf::KIND"), walk("Outer::Leaf").new.kind
constants = Outer.constants.map { |c| Outer.const_get(c) }
p constants.sort_by(&:to_s)
[Outer, Outer::Node, Outer::Leaf].each { |m| m.constants.sort.each { |c| p [m, c, m.const_get(c)] } }
klass = [Outer].first.const_get("Leaf".dup)
p klass.new.kind, klass::KIND, klass.name
value = [Outer].first.const_get("LIMIT".dup)
p value + 1
if [Outer].first.const_defined?("LIMIT".dup) && ![Outer].first.const_defined?("LIMITS".dup)
  puts "defined"
end
[Float, Process, File, Math, Encoding, Errno, IO].zip(%w[DIG WNOHANG SEPARATOR PI UTF_8 ENOENT SEEK_SET]).each do |m, c|
  p [m, c, m.const_get(c), m.const_defined?(c), m.const_defined?(c, false)]
end
[Float, Object].each { |m| p m.const_defined?("Math::PI".dup), m.const_defined?("Math::NOPE".dup) }
