# The tree of an eval that no other eval uses goes when it has run, and its
# defs are their text alone until a call (fx_eval_in, fx_ran_drop of
# src/load.c): what the program still has of the code works as before
class Made
  %w[one two].each_with_index do |n, i|
    class_eval <<~RUBY, "made/#{n}.rb", 10 * i + 5
      # a comment
      def #{n}(a, b = #{i}, *c, k: "#{n}", &blk)
        x = <<~TEXT
          \#{a} in the text of #{n}
        TEXT
        [x, b, c, k, blk&.call, __method__, __LINE__, __FILE__]
      end
      attr_accessor :#{n}_attr
      alias_method :#{n}_again, :#{n}
      private def #{n}_hidden = :hidden
      def self.#{n}_class; /#{n}/; end
      def #{n}_fails(k)
        k == 0 ? raise("in #{n}") : nil.nope
      end
    RUBY
  end
end
m = Made.new
p m.one(1), m.two(2, 3, 4, k: 5) { 6 }, m.two_again(1)[0, 4]
p Made.instance_method(:one).source_location, Made.instance_method(:two).source_location, Made.instance_method(:two).parameters
p m.send(:one_hidden), m.respond_to?(:two_hidden), Made.one_class.equal?(Made.one_class), Made.two_class
[0, 1].each do |k|
  m.two_fails(k)
rescue StandardError => e
  p e.class, e.backtrace_locations.first.path, e.backtrace_locations.first.lineno
end

# what a Proc, a Binding or a Method of the code has
def counter
  n = 10
  eval("y = 1; /z/; [-> { n += y; y += 1; n }, binding, proc { |a, b = y| [a, b, n] }]")
end
c, b, q = counter
p c.call, c.call, q.call(7), b.local_variables.sort, b.eval("y + n"), b.eval("def self.on_b(v = 1) = v; z = y; /q/; z")
p b.local_variable_defined?(:z), b.eval("z"), b.local_variable_get(:n)
b2 = binding
3.times { |i| b2.eval("t#{i} = #{i}; def eval_top#{i}(a) = [a, #{i}]; /r/") }
p b2.eval("[t0, t1, t2]"), eval_top0(1), eval_top2(2)

# the code stops in its middle, by a jump, a raise or a switch
def jumps(k)
  r = catch(:out) { [1, 2, 3].each { |x| eval("/j/; return [:returned, x] if k == 0; def self.jumped = :late; throw :out, x if k == 1; x") } }
  [r, respond_to?(:jumped)]
end
p jumps(0), jumps(1), jumps(2), jumped
begin
  eval("def before_raise(a) = [a, :before]\ndef after_block(a)\n  yield a\nend\nraise ArgumentError, 'stop'\ndef never; end", nil, "stops.rb", 7)
rescue ArgumentError => e
  p e.message, e.backtrace.first[/\A[^:]+:\d+/], before_raise(1), after_block(2) { |v| v * 2 }
end
f = Fiber.new { eval("a = Fiber.yield(1); def in_fiber(x)\n  [x, :fiber]\nend; b = Fiber.yield(a + 1); /s/; in_fiber(b)") }
p f.resume, f.resume(5), in_fiber(0), f.resume(9), f.alive?

# instance_eval, a nested eval, a class body, a loop and a line of its own
o = Object.new
o.instance_eval("@v = 3\ndef single(a)\n  [a, @v]\nend", "single.rb", -3)
p o.single(1), o.method(:single).source_location, o.singleton_methods
p eval("eval('def deep(a = [1, 2])\n a.sum\nend; eval(\"def deeper(z)\n deep([z, z])\nend\"); /w/'); deep + deeper(4)")
eval("class Body\n  LIST = [1, 2].map { |x| x + 1 }\n  LIST.each { |v| define_method(:\"v\#{v}\") { |k = v| [k, LIST] } }\n  def list\n    LIST\n  end\nend")
p Body.new.v2, Body.new.v3(1), Body.new.list
p (1..3).map { |i| eval("i = 0; while i < 5\n i += 1; next if i.odd?; /k/\nend; def looped#{i}(a)\n a + #{i}\nend; i") }, looped1(1), looped3(1)
eval("# frozen_string_literal: true\ndef lit\n  'lit'\nend\ndef lit2 = +'x'")
p lit.frozen?, lit2.frozen?, lit.equal?(lit)
begin
  eval("/n/; undefined_name_here + 1", nil, "names.rb", 3)
rescue NameError => e
  p e.name, e.message.start_with?("undefined local variable or method"), e.backtrace.first[/\A[^:]+:\d+/]
end
p 20.times.map { |i| k = Class.new; k.class_eval("def same(a = #{i})\n  [a, /s/]\nend"); k.new.same.first }.sum
GC.start
p m.one(1).first, c.call, o.single(2)

# a heredoc that starts before the def on its line has its text in the def
eval("p [<<~A, def beside(x)\n  some (text\nA\n  [x, :beside]\nend\n]")
Made.class_eval("LETTER = <<~A; def after_text(x)\n p :not_code\nA\n [x, 1]\nend\n")
Made.class_eval("class << self; def in_self(x)\n [x, <<~B]\n in \#{x}\n B\nend; end\nLIST = [0] << def shifted(x)\n [x, 2]\nend\n")
p beside(1), m.after_text(1), Made::LETTER, Made.in_self(2), m.shifted(3), Made::LIST
