# The walker runs a copy of the tree that prism makes: the names, the texts and the numbers of the source stay when the
# memory of the parser is gone (src/tree.c)
require_relative "lib_tree_copy/once"
eval("[" + (1..4000).map { |i| "[#{i}, 'a\\t#{i}', :\"b\\t#{i % 9}\"]" }.join(",\n") + "]").then { |a| p a.size, a[3999], a[8][2] }

p Once::BIG, Once::TEXT, Once::TOTAL, Once::KEEP.size
p Once::KEEP[0].call, Once::KEEP[1].call(1, 2), Once::KEEP[2].call, Once::KEEP[0].parameters
p InBlock1.new.m1, InBlock1.new.m1(8), InBlock2.made, InBlock2.val = 4
p Once::Inner::LIST, Once::Inner.new.go(1, k: 2, z: 3) { |x| [x] }, Once::Inner.new.go(1)
p Once::Broken::MSG, Once::Broken::DONE, Once::Broken::HELD.local_variable_get(:x), Once::Broken::HELD.eval("[x, e.message, self]")
o = Once::Asg.new
p o.run("on 2026/12"), o.run("on 1999/01"), o.run("none"), Once::AT_LINE, Once::RX, Once::RX.match?("P/PLAIN7\u00c9")

# files where only a Binding holds something, and where nothing does
require_relative "lib_tree_copy/bound"
require_relative "lib_tree_copy/plain"
junk = 200.times.map { |i| eval("a = #{i}; class Object; q = to_s; q.size; end; def junk#{i}(z) = [z, #{i}]; a") }
GC.start
no, with = Bound::NoLocals::WHERE, Bound::WithLocals::WHERE
p junk.sum, no.local_variables.size - no.local_variables.uniq.size, no.receiver, no.eval("d = 4; [d, self, Module.nesting]")
p with.local_variables.first(2), with.eval("b << a + 5; b"), with.eval("[a, self]"), with.source_location[1]
with.local_variable_set(:a, 9)
with.local_variable_set(:fresh, 1)
p with.eval("[a, b.size, fresh]"), PlainOnce::LIST, PlainOnce::A.new.go, PlainOnce.on

# an eval that makes a method or a class: its defs stay, and so do its blocks that something holds
class Made; end
made = 5.times.map do |i|
  Made.class_eval(<<~RUBY, "made_#{i}.rb", 10)
    outer = "loc\\t\#{#{i}}"
    def m#{i}(a, b = "d\\t#{i}", *c)
      yield(a) if block_given?
      s = 0
      a.times { |x| s += x }
      while s > 100 do s -= 1 end
      [a, b, c, s, __method__, __LINE__, __FILE__]
    end
    define_method(:p#{i}) { |z = 1| [outer, z, 3.times.map { |q| q * z }] }
    class << self; def on_class#{i} = [name, #{i}]; end
    [1, 2].each { |q| (@held ||= []) << -> { [q, outer] } }
    instance_variable_get(:@held)
  RUBY
end
m = Made.new
got = []
p m.m0(3), m.m4(20, 1, 2) { |v| got << v }, got, m.p3, m.p2(2), Made.on_class1, made.last.map(&:call)
p Made.instance_method(:m2).source_location, Made.instance_method(:p2).source_location, Made.instance_method(:m1).parameters
p 60.times.map { |i| m.m1(i)[3] }.sum

b = binding
b.eval("kept = [1, 2]; def from_eval(x) = x.map { |y| y + 1 }; adder = ->(k) { kept << k }")
p from_eval([1, 2]), b.local_variable_get(:adder).call(9), b.local_variable_get(:kept), b.eval("kept.size")
p eval("def named_later = :\"n\\tl\"; binding").local_variables.include?(:got), named_later

begin
  Made.class_eval("def before_it = [:ok, __LINE__]\n\nraise 'in the middle'\n", "mid.rb", 7)
rescue => e
  p e.message, e.backtrace.first[/mid\.rb:\d+/], m.before_it
end
begin
  Made.class_eval("def fine = yield\nclass Bad\n  yield\nend", "bad.rb", 3)
rescue SyntaxError => e
  p e.message[/bad\.rb:\d+/], m.respond_to?(:fine)
end
p eval("def flips(r) = r.select { |x| true if (x == 2)..(x == 4) }; (1..6).select { |x| true if (x == 3)..(x == 5) }"), flips(1..6)
p eval("def res_def = __method__; [1, 2].each { |x| break x * 7 }"), res_def

# a warning of the parser goes to the program, which can parse and raise in it
class Stop < StandardError; end
$texts, $raise = [], false
module Warning
  def self.warn(text, **)
    $texts << Object.new.instance_eval("def seen(x) = [x, :w]; seen(#{text.lines.size})")
    raise Stop, "in warn" if $raise
  end
end
verbose, $VERBOSE = $VERBOSE, true
p eval("def after_warning = 1 == 2; 5 == 6; 7"), after_warning, $texts.uniq
$raise = true
begin
  eval("def never = 1; 5 == 6; 7")
rescue Stop => e
  p e.message, respond_to?(:never, true)
end
$VERBOSE = verbose

# threads that parse at the same time
p 6.times.map { |i|
  Thread.new { 30.times.map { |j| eval("def t#{i}_#{j}(a) = [a, \"\\t#{i}\", { k#{j}: :\"s #{j}\" }.to_a]; t#{i}_#{j}(#{j})").tap { Thread.pass } }.last }
}.map(&:value)
