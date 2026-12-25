# A required file keeps the bodies of its larger defs as text, and the first
# use of one parses it (fx_defs_drop, src/load.c)
require_relative "lib_dropped_defs/big"

b = Big::Base.build(1, 9, 8, k: 7, z: 6) { :blk }
p b.instance_variables, b.instance_variables.map { |v| v == :@blk ? b.instance_variable_get(v).call : b.instance_variable_get(v) }
p b.instance_variable_get(:@lit).frozen?
puts b.text, b.text
2.times { b.blocks([1, nil, 2]) { |*a| p a } }
p b.blocks([:stop]) { }, b.blocks([5]).to_a
p b.nested, b.inner_def(3), b.line[0, 2]
p b.fails(:raise)
%i[nomethod frozen].each do |k|
  b.fails(k)
rescue NoMethodError, FrozenError => e
  p e.class, e.backtrace_locations.first.lineno
end
p b.instance_variable_get(:@log)
p b.match("on 2026-12 ok"), b.match("no")
p b.flip(1..6), b.flip(0..3)
p b.send(:hidden, 4)
s = Big::Sub.new(3)
p s.text, s.ünïcode, s.pattern({ name: "n", tags: [1, 2] }), s.pattern([2.5]), s.pattern(nil), s.pattern(1), s.tail(9)
m = Big::Sub.instance_method(:pattern)
p m.arity, m.parameters, m.source_location[1], Big::Base.instance_method(:initialize).parameters
class Big::Sub
  alias_method :old_tail, :tail
  def tail(n) = [:new, old_tail(n)]
end
p s.tail(2), s.method(:pattern).unbind.bind(s).call([1])
ths = 4.times.map { |i| Thread.new { Big::Base.new(i).text.size } }
p ths.map(&:value)
p Big::OBJ.jump, Big.constants_in_def.frozen?
class Object; def self.method_added(n) = (puts "added #{n}" if n == :ünïcode); end
load File.join(__dir__, "lib_dropped_defs/big.rb")
