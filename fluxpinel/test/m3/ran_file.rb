# The tree of a required file goes once the file ran, but for its defs and
# the blocks that something still holds (fx_ran_drop, src/load.c)
require_relative "lib_ran_file/code"
require_relative "lib_ran_file/flip"
junk = Array.new(2000) { |i| "x" * (i % 200) }   # memory over what was freed
eval("[" + (1..3000).map { |i| "[#{i}, 'a#{i}', :b#{i % 9}]" }.join(",") + "]").size

p Ran::LIST, Ran::TEXT, Ran::RES, Ran::RES.map { |r| r.match?("plain in1terp once2") }
pr = Ran::PROCS
p pr[0].call, pr[0].call(1, 2, k: 3), pr[0].parameters, pr[0].arity, pr[0].source_location[1]
p pr[1].call(8), pr[0].call[3], pr[2].local_variables.sort.first(3), pr[2].local_variable_get(:seen)
p pr[2].eval("seen.size + w"), pr[2].receiver
p pr.drop(3).map(&:class)
l = pr.select { |x| x.is_a?(Proc) && x.lambda? && x.arity == 0 }.first
p l.call, l.call
b = pr.select { |x| x.is_a?(Binding) }.last
p b.local_variable_get(:inner), b.eval("[q, n, inner]")
o = Object.new.extend(Ran)
p o.m10, o.m20(1), Ran.instance_method(:m10).parameters, Ran.instance_method(:m10).source_location[1]
p Ran::ENUM.to_a, Ran::ENUM.next, Ran::LAZY.first(3)
p Ran::FIBER_1, Ran::FIBER.resume(:two), Ran::THREAD.value, Ran::HASH[:q]
x = Ran::Base.new(4)
p x.one, x.two, x << 1, Ran::Base.each_kind.to_a, Ran::Base.run, Ran::Base.send(:hidden)
p Ran::Base::ERR.message, Ran::Base::ERR.backtrace_locations[0].lineno, Ran::Base::CLEAN
p Ran::Err.new(1).three, Ran::Err::NAME_ERR.name, Ran::Err::NAME_ERR.detailed_message(highlight: false)
p Ran::S.new(1, 2).sum, Ran::X, Ran::K.new(3).k, Ran::K.new(3).from_mod
p Ran::PATTERN, Ran::W, Ran::Later.new.x, ran_kernel
p Ran.const_source_location(:LIST)[1], Ran.const_source_location(:Base)[1], Ran.const_source_location(:S)[1]
begin
  Ran.module_eval("class LIST; end")
rescue TypeError => e
  puts e.message.lines.map { |t| t.sub(/\A.*code\.rb/, "code.rb") }
end
p FLIP_A, flip_b
class Ran::Base
  def one; [:again, @v]; end
end
p x.one, junk.size
