# Method#arity comes from the first parse of a def (FxDef.arity), and what asks
# for the parameters does not keep the def's tree: the answers stay the same
# before and after a call, and after the def went back to its text
require_relative "lib_def_arity/shapes"

def tells
  (Shapes.instance_methods(false).sort - [:respond_to_missing?]).map do |n|
    m = Shapes.instance_method(n)
    [n, m.arity, m.parameters, m.inspect[/\(.*\)/]]
  end
end
before = tells
before.each { |t| p t }
4.times do
  GC.start
  tells == before or abort "another answer"
end
m = Shapes.method(:on_class)
p m.arity, m.unbind.arity, m.to_proc.arity, m.to_proc.lambda?, m.curry(3).arity
p %i[many many_opt edge edge_opt].map { |n| Many.instance_method(n).arity }
p Many.instance_method(:many_opt).parameters.last, Many.new.many(*1..130), Many.new.many_opt(*1..127)
s = Shapes.new
p s.none, s.req(1, 2), s.opt(1), s.rest(1, 2, 3), s.post(1, 2, [3, 4], 5), s.keys(1, k: 2, z: 3), s.need(1, k: 2)
p s.only_need(k: 1), s.only_keys, s.no_keys(1), s.anon(1, k: 2) { 3 }, s.all(1, k: 2) { 3 }, s.blk(1) { |x| x + 1 }, s.short(1)
4.times { GC.start }
p tells == before
begin
  s.req(1)
rescue ArgumentError => e
  p e.message, e.backtrace_locations[0].lineno
end
p s.respond_to?(:ghost), s.respond_to?(:ghost, true)
p Hash.try_convert(One.new), Hash.try_convert(Two.new), One.instance_method(:respond_to?).arity
