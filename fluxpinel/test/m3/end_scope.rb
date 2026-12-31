# END { }: its statements see the scope of the statement, which can be over, or wait in a Fiber
END { x = 1; q = -> { x += 1 }; q.call; p x; b = binding; b.eval("x = 9"); p x }
END { [1].each { private; def zork = 1 }; begin; 5.zork; rescue NoMethodError; puts $!.message; end }
class A; END { p self; p Module.nesting; def inner = 7; p A.new.inner } end
END { begin; eval("return"); rescue LocalJumpError; p $!.message; end; puts "after" }
END { p [1, 2, 3].each { |x| break x if x == 2 } }
END { begin; raise "x"; rescue => e; puts e.backtrace; p e.backtrace_locations.map { |l| [l.lineno, l.label] }; end }
END { def yields = yield; yields { next }; puts "next" }
END { p __method__; p eval("__LINE__") }
[1].each { |i| END { p i; at_exit { p [:nested, i] } } }
f = Fiber.new do
  y = 5
  END { p [1, 2, 3].each { |x| break x + y if x == 2 }; [1].each { private }; puts "fiber" }
  Fiber.yield
end
f.resume
def in_method(z)
  END { p z, __method__; puts caller(0); [z].each { |q| break q } }
  z += 1
  Fiber.yield z
end
g = Fiber.new { in_method(1) }
p g.resume

# a hook that raises leaves no frames for the next one
def deep = yield
at_exit { puts caller(0) }
at_exit { deep { [1].each { exit 0 } } }
puts "main"
