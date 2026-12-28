# a constant is found from the statement that defines it on, whatever class and name the run gives
def look(mod, name)
  v = mod.const_get(name)
  v.is_a?(Module) ? v.to_s : v.inspect
rescue NameError => e
  "#{e.class}: #{e.message}"
end

def show(tag, *mods)
  mods.each do |m|
    %w[EARLY LATE Late Inner DEEP Made LOADED].each do |n|
      puts "#{tag} #{m}.#{n} #{look(m, n)} #{m.const_defined?(n)} #{m.const_defined?(n, false)}"
    end
  end
end

module Host
  EARLY = 1
end
class Plain; end
show("first", Host, Plain, Object)
module Host
  LATE = [2, 3]
  class Late; DEEP = "deep"; end
  module Inner; end
end
show("reopened", Host, Plain, Object, Host::Late)
Host.const_set(:Made, Class.new)
LATE = "top late"
show("set", Host, Plain, Object)
Host.send(:remove_const, :EARLY)
show("removed", Host, Object)
class Plain
  include Host
end
show("included", Plain)
class Host::Late
  LATE = :nearer
end
show("nearer", Host::Late)

if ARGV.size == 99
  class Never; NOPE = 1; end
  NEVER = 2
end
[Object, Host].each { |m| %w[Never NEVER].each { |n| puts look(m, n), m.const_defined?(n) } }

def later
  Object.const_set(:Dyn, 5) if ARGV.size == 98
  [Object].map { |m| look(m, "AT_END") }
end
p later
AT_END = 9
p later

[Object, Host].each do |m|
  k = Class.new
  p k.const_defined?("LATE".dup), k.const_get("LATE".dup)
end
s = Host.singleton_class
p s.const_defined?("Host".dup), s.const_get("String".dup), s.const_defined?("LATE".dup), s.const_defined?("EARLY".dup)
begin
  s.const_get("Inner".dup)
rescue NameError => e
  p e.message
end
sub = Class.new(Host::Late)
p sub.const_get("DEEP".dup), sub.const_get("LATE".dup), sub.const_defined?("DEEP".dup, false)
