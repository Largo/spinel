# Compiled code: break, next and return that leave a block, a begin or a loop.

def run = yield
def run2(a, b) = yield(a, b)
def ret1 = run { return 1 }
def ret2(x)
  run { run { return x if x; :inner }; :outer }
end
def ret3(a)
  a.each { |v| return v, a.size if v > 2 }
  :none
end
def ret4(a) = a.map { |v| v > 1 ? (return [v]) : v }
def ret5
  run { begin; return 1; ensure; $e = :ran; end }
  2
end
def ret6 = run { begin; return 1; ensure; return 2; end }
def ret7(h)
  h.each_pair { |k, v| return k if v }
  nil
end
def ret8
  [1, 2].each { |x| [3, 4].each { |y| return x * y if y == 4 } }
end
def ret9 = run { while true do return :loop end }
def ret10(n)
  n.times { |i| begin; raise "x" if i == 1; rescue; return i; end }
  :no
end
def brk1 = run { break }
def brk2 = run { break 1, 2 }
def brk3(a) = a.each { |x| break x * 2 if x > 1 }
def brk4 = [run { run { break 5 }; 6 }, run { x = run { break 5 }; break x + 1 }]
def brk5(a) = a.each_with_index { |x, i| begin; break [x, i] if i == 1; ensure; $e = i; end }
def brk6(n)
  r = []
  while n > 0
    n -= 1
    begin
      next if n.odd?
      break if n < 2
      r << n
    ensure
      r << :e
    end
  end
  r
end
def nxt1 = run { next 7; 8 }
def nxt2(a) = a.map { |x| next if x == 1; next x, x if x == 2; x }
def nxt3(a) = a.map { |x| begin; next x + 1 if x.odd?; 0; rescue; 9; end }
def lam = [lambda { return 3; 4 }.call, lambda { run { return 5 }; 6 }.call, -> { [1].each { |x| next x }; 7 }.()]
def prc = proc { |x| next x if x; :nope }
def dead = proc { return 1 }
def deadb = proc { break 1 }
def two = run2(1, 2) { |a, b| return a + b }
define_method(:dm) { |x| run { return x }; 0 } if respond_to?(:define_method, true)
class D; define_method(:dm) { |x| run { return x + 1 }; 0 }; def run = yield; end
def val(x) = (y = run { x ? (break 1) : 2 }; [y, (x and return :early), 3])
def nest(n) = n == 0 ? 0 : run { return 1 + nest(n - 1) }
def thr = Thread.new { run { next 3 } }.value
def enm = Enumerator.new { |y| 3.times { |i| y << i } }.each { |x| return x if x == 2 }

def all
  h = [ret1, ret2(1), ret2(nil), ret3([1, 2, 3]), ret3([1]), ret4([1, 2]), ret5, $e, ret6, ret7({ a: nil, b: 1 }), ret7({}), ret8, ret9, ret10(3), ret10(1)]
  h.push(brk1, brk2, brk3([1, 2, 3]), brk3([1]), brk4, brk5([5, 6, 7]), $e, brk6(6), nxt1, nxt2([1, 2, 3]), nxt3([1, 2, 3]), lam)
  h.push(prc.call(1), prc.call, (dead.call rescue [$!.class, $!.message, $!.backtrace[0][/\d+(?=:in)/]]), (deadb.call rescue [$!.class, $!.message]))
  h.push(two, D.new.dm(4), val(nil), val(1), nest(20), thr, enm)
end
60.times { all }
p all
p [1, 2].each { |x| break :top if x == 2 }
