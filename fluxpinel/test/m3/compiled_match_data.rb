# $~ of compiled code: which methods keep a match of their own, what eval, send, a block and a binding see of it, and
# that a method of the program under the name of a searching one changes nothing.

def a(s, r) = s[r]
def b(s, r) = [s.index(r), s.partition(r), s.start_with?(r), s.slice(r), s.split(r), s.rindex(r), s.byteindex(r)]
def c(s, r); x = s[r]; yield; x; end
def d(s, r); s[r]; $~ && $~[0]; end
def e(s, r); s[r]; eval("$~[0]"); end
def f(t); eval("'xyz'[/y/]; $~[0] + $`"); end
def g(s, r); [1, 2].map { |i| s[r] }; end
def h(s, r); [1].each { s[r] }; $~; end
def i(s, r); s = +s; s[r] = "QQ"; s; end
def j(s, r); binding.eval("s[r]; $~[0]"); end
def k(s, r); s.send(:[], r); $~ && $~[0]; end
def l(s, r) = proc { s[r]; }
def m(s, r); s.instance_eval("self[/b/]; $~[0]"); end
def n(s, r); s.scan(r) { return $~[0] }; end
def o(s, r); :abc[r]; end
def sliced(s, r); s = +s; s.slice!(r); s; end
def q(s, r, &b); s.index(r); b.call(1); end
"zzz" =~ /z/
"foobar" =~ /o+/
T = $~
3.times do
  p a("abc", /b/); p $~
  p b("abc", /b/); p $~
  p c("abc", /b/) { "blk" =~ /l/ }; p $~
  "foobar" =~ /o+/
  p d("abc", /b/); p $~
  p e("abc", /b/); p $~
  p f("abc"); p $~
  p g("abc", /b/); p $~
  p h("abc", /b/); p $~
  p i("abc", /b/); p $~
  p j("abc", /b/); p $~
  p k("abc", /b/); p $~
  p l("abc", /b/).call; p $~
  p m("abc", /b/); p $~
  p n("abc", /b/); p $~
  p o("abc", /b/); p $~
  p sliced("abc", /b/); p $~
  p q("abc", /b/) { |x| "hello" =~ /l+/; x }; p $~
  "foobar" =~ /o+/
  begin; i("abc", /x/); rescue IndexError => e1; p e1.message; end; p $~
end
class Foo; def [](x) = (x =~ /q/; 5); def t(r) = self[r]; end
"foobar" =~ /o+/
40.times { Foo.new.t("q") }
p $~
