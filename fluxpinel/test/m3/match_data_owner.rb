# $~ of a method stays its own, whatever set it, and the caller keeps the one it has
R = Regexp.new("b(.)")
WORDS = [Regexp.new("x"), "abc"]
H = { "abc" => 1 }
ONE = /a(b)/
class Word < String; end
def by_case(s, r) = (H[s]; case s when r then 1 else 2 end)
def by_const(s) = (case s when ONE then 1 else 2 end)
def by_list(s) = (case s when Integer, *WORDS then 1 else 2 end)
def by_class(s) = (case s when Integer then 1 when Word, String then 2 end)
def by_in(s, r) = H[s] || (s in ^r)
def by_in_const(s) = (case s; in ONE then 1; in String then 2; end)
def by_in_deep(s) = ({ a: [s] } in { a: [ONE] })
def by_any(s, r) = [H[s], [s].any?(r), [s].none?(r), [s].all?(r), [s].one?(r)]
def by_eqq(s, r) = [H[s], r === s]
def by_before(s, r) = [H[s], [s].slice_before(r).to_a, [s].slice_after(r).to_a]
def by_send(s, r) = [H[s], s.send(:match, r)]
def by_text(s, r) = [H[s], s.__send__("sub", r, "")]
def by_inject(s, r) = [H[s], [s, r].inject(:=~)]
def by_public(s, r) = [H[s], s.public_send(:gsub, r, "")]
def by_find(s, r) = [H[s], [r].find { |x| x === s }]
def by_each(s, r) = [H[s]].each { case s when r then 1 end }
def by_proc(s, r) = (s[r]; proc { |x| r === x })
names = %i[by_case by_const by_list by_class by_in by_in_const by_in_deep by_any by_eqq by_before by_send by_text by_inject by_public by_find by_each]
out = nil
40.times do
  out = []
  names.each do |n|
    %w[abc xyz].each do |s|
      "zzfoo" =~ /o+/
      out << [n, method(n).arity == 2 ? send(n, s, R) : send(n, s), $~]
    end
  end
  "zoo" =~ /o(o)/
  q = by_proc("abc", R)
  q.call("xbz")
  out << $~
end
out.each { |x| p x }

# the last match of a method that is asked for in another way
def ev(b, t) = b.eval(t)
def ev2(&b) = b.binding.eval("$1")
def a(s, r) = (s[r]; ev(self.binding, "$1"))
def b(s, r) = (s[r]; ev2 { })
def c(s, r) = (s.index(r); Regexp.send(:last_match, 1))
def d(s, r) = (s.index(r); send(:eval, "$1"))
def e(s, r) = (s.index(r); Regexp.method(:last_match).call(1))
def f(s, r) = (s.partition(r); [s].each { |x| return ev2 { x } })
def g(s, r) = (s = +s; s.slice!(r); ev2 { })
def h(s, r) = (s = +s; s[r] = "QQ"; ev2 { })
def i(s, r) = (s.start_with?(r); ev2 { })
def j(s, r) = (s.index(r); ev2 { s.rindex(r) })
def k(s, r) = (ev2 { s })
40.times do
  "zoo" =~ /o(o)/
  out = [a("abc", R), b("abc", R), c("abc", R), d("abc", R), e("abc", R), f("abc", R), g("abc", R), h("abc", R), i("bcd", R), j("abc", R), $1]
end
p out
