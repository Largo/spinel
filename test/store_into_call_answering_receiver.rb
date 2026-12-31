# A store into what a call answers is one into its receiver: clear, sort!,
# reverse!, each and the like answer the Array or Hash itself, which has to
# hold the new kind whatever variable names it.
K = [3, 1, 2]
K.clear.push(:n)
L = [3, 1, 2]
L.reverse!.push(1.5)
F = [2.5]
F.sort!.unshift("x")
J = { a: 1 }
J.clear["x"] = "y"
$g = [1.5]
$g.clear << "x"
p K, L, F, J, $g
class C
  T = [1]
  def initialize; @a = [1]; @h = { a: 1 }; end
  def t = T
  def go
    @a.rotate!.push(nil, :b)
    @h.compare_by_identity.store(:k, "v")
    t.sort!.push("x")
    [@a, @h, T]
  end
end
p C.new.go
def hash; a = { a: 1 }; a.compact!; a.clear.store("k", :v); a; end
def chain; a = { a: 1 }; a.merge!({ b: 2 }).store("q", 1); a.delete_if { false }["t"] = :u; a; end
def array; a = [1, 2]; b = a; a.each { |e| e }.concat(["x"]); [a, b]; end
def kept; $h ||= { a: 1 }; end
kept.each { }["z"] = 4
p hash, chain, array, $h
