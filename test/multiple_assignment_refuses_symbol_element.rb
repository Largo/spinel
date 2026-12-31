# spinel: not-cruby
# (CRuby's Arrays and Hashes hold the Symbol and true)
# A Symbol or a boolean among the values of a multiple assignment does not
# go into a declared Array or Hash of numbers as its number in C: the store
# raises, as a plain one does, and the targets before it keep their values.
#: (Array[Integer]) -> Array[Integer]
def two(a)
  a[0], a[1] = 5, :r
  a
end
#: (Array[Integer], Integer) -> Array[Integer]
def past(a, n)
  a[n], x = nil, 1
  a[n + 1], x = true, x
  a
end
#: (Array[Float]) -> Array[Float]
def flt(a)
  x, a[0] = 2, false
  a
end
#: (Hash[String, Integer]) -> Hash[String, Integer]
def hsh(h)
  h["a"], h["b"] = 7, :s
  h
end
a = [1, 2]
begin; p two(a); rescue TypeError => e; puts e.message; end
p a
begin; p past([1, 2], 4); rescue TypeError => e; puts e.message; end
begin; p flt([1.5]); rescue TypeError => e; puts e.message; end
h = { "z" => 1 }
begin; p hsh(h); rescue TypeError => e; puts e.message; end
p h
# an Array and a Hash of the program's, which nothing declares, hold them
b = [1, 2]
b[0], b[1] = :r, true
p b
c = { "z" => 1 }
c["a"], c["b"] = :s, false
p c
