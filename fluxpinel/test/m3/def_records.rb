# A def of a required file is its text alone until something reads its node
# (FxDef, fx_defs_drop of src/load.c): what a method tells of itself, a first
# call, and the defs that run more than once
require_relative "lib_def_records/parts"
require "stringio"

Parts::SEEN.each { |s| p s }
w = Parts::Watch.new
p w.nothing, w.one(1), w.nothing_with(1, d: 2), -w, w.passes(1, k: 2)
w[1] = 2
p w.set
begin
  w.nothing_with
rescue ArgumentError => e
  puts e.message
end
p Parts::Watch.method(:on_self).parameters, Parts::Watch.method(:on_self).arity
p Parts::Watch.private_instance_methods(false), w.send(:hidden, 1)
puts Parts::Watch.instance_method(:hidden).inspect.sub(/\S*lib_def/, "lib_def")

d = Parts::Defaults.new
p d.heredoc, d.heredoc("x"), d.heredoc_behind, d.method(:heredoc).arity
p (1..5).map { |x| d.flips(x) }
a, f = d.procs(1)
p a, f.call, f.call
begin
  d.fails(1)
rescue => e
  p e.message, e.backtrace_locations.first.lineno, e.backtrace_locations.first.base_label
end
p d.after(1, 2).first(5), d.after(1, 2, 3, 4, 5, k: 0, z: 1).then { |l| l[0, 5] + l.last.to_a }, d.under(1, 2, 3)
p Parts::Defaults.instance_method(:after).parameters, Parts::Defaults.instance_method(:under).parameters
flat = ->(l) { l.flat_map { |v| v.is_a?(Hash) ? v.to_a : [v] } }
p flat[Parts::Down.new.pass(1, 2)], flat[Parts::Down.new.pass(1, 2, 3, 4, k: 5, z: 6) { :blk }], Parts::Down.new.none(1)

ks = Parts::MANY
p ks.map { |k| k.new.again(0).first(2) }, ks.map(&:klass_again)
o = ks[0].new
p o.again(1)[2].equal?(o.same(1)[2]), o.method(:again) == o.method(:same), o.method(:again).unbind == ks[1].instance_method(:again)
p ks.map { |k| k.instance_method(:same).source_location[1] }.uniq.size, ks[1].instance_method(:same).name

b1, b2 = Class.new, Class.new
[b1, b2].each { |k| Parts::KEPT.call(k) }
p b1.new.late(1), b2.new.late(2, b: 3), b1.instance_method(:late).parameters
p Parts::OBJ.own(1, 2), Parts::HOLD.first.own, Parts::HOLD.first.other, Parts::OBJ.method(:own).arity
p Parts.outer, Parts.inner, Parts.method(:inner).source_location[1], Parts.respond_to?(:never)

using Parts::Refined
p 4.doubled, 4.doubled(3)

2.times do |i|
  Parts.raises(i + 1)
rescue ArgumentError, NoMethodError => e
  p e.class, e.backtrace_locations.first(2).map(&:lineno), e.backtrace_locations.first.base_label
end
begin
  Parts.raises
rescue ArgumentError => e
  p e.message, e.backtrace_locations.first.lineno
end

begin
  require_relative "lib_def_records/stops"
rescue RuntimeError => e
  p e.message, Stops.new.before(1), Stops.instance_methods(false)
end

# the first call of one method in many threads
class Parts::Defaults
  prepend(Module.new { def after(*, **) = [:prepended, super] })
end
p 8.times.map { |i| Thread.new { Parts::Up.new.pass(i, i, k: i) } }.map(&:value).map(&:first)
p flat[d.after(1, 2).last]

log = []
tp = TracePoint.new(:call, :return) { |t| log << [t.event, t.method_id, t.lineno, t.event == :call ? t.parameters : t.return_value] if t.path.end_with?("parts.rb") }
tp.enable { ks[2].new.again(7, 8); w.nothing }
log.each { |l| p l }

m = Parts::Watch.instance_method(:one)
Parts::Watch.class_eval { undef_method :one }
p m.bind_call(w, 5), m.parameters
m = Parts::Watch.instance_method(:set)
Parts::Watch.send(:remove_method, :set)
p m.bind(w).call, w.respond_to?(:set)
class Parts::Watch
  define_method(:taken, Parts::Watch.instance_method(:nothing_with))
end
p Parts::Watch.instance_method(:taken).parameters == Parts::Watch.instance_method(:nothing_with).parameters
p fork { exit!(Parts::Up.new.none(1) == :none ? 0 : 1) }.then { Process.wait(_1); $?.exitstatus } if Process.respond_to?(:fork)
p Parts.after_text(1)
