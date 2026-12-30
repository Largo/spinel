# Compiled code: whose $~ is it? Frames with and without a match, Procs that outlive their method, raise, Fiber, Thread.

def has(s) = s =~ /(\w)(\d+)/ ? [$1, $2, $~.pre_match, $'] : [$~, $1]
def nest(s)
  s =~ /([a-z]+)/
  a = has(s)
  b = has("---")
  GC.start if s.size == 3
  [a, b, $1, $~ && $~.post_match]
end
def mk(s)
  s =~ /(.)(.)$/
  [proc { [$1, $2] }, proc { |t| t =~ /(.)(.)$/; $1 }, -> { $~ && $~.to_a }]
end
def deep(n, s)
  return $1 if n == 0
  s =~ /(#{n})/
  r = deep(n - 1, s)
  [$1, r]
end
def rz(s)
  s =~ /(z)/
  begin
    [1].each { |x| s =~ /(y)/; has("q9"); raise "x" }
  rescue
    $1
  end
end
def many
  "abcdefghijklmnopq" =~ /(a)(b)(c)(d)(e)(f)(g)(h)(i)(j)(k)(l)(m)/
  has("x1")
  [$13, $~.size, $+, $`]
end
def big
  re = Regexp.new((1..70).map { "(.)" }.join)
  ("ab" * 50) =~ re
  has("x1"); nest("ab1")
  [$~.size, $~[69], $70]
end
def fib
  "m1" =~ /(\d)/
  f = Fiber.new { a = $1; "n2" =~ /(\d)/; Fiber.yield [a, $1]; $1 }
  r = [f.resume, $1, f.resume, $1]
  t = Thread.new { "k7" =~ /(\d)/; Thread.pass; $1 }.value
  r + [t, $1]
end
def searchonly(s, k); s[k]; end
def outer(s)
  s =~ /(b)/
  x = searchonly(s, /(c)/)
  [x, $1, searchonly({ 1 => 2 }, 1), searchonly([3], 0)]
end
r = nil
50.times do
  ps = mk("ab")
  r = [nest("abc12"), nest("a-1"), nest("---"), ps[0].call, ps[1].call("xy"), ps[0].call, ps[2].call, deep(4, "1234"), rz("xyz"), many, big, fib, outer("abc"), $~, $1]
end
r.each { |x| p x }
