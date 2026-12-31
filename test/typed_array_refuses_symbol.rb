# spinel: not-cruby
# (CRuby's Arrays hold the Symbol and true)
# A Symbol and a boolean are integers in C. A declared Array of Integers or of
# Floats, which holds no such element, takes one as the number it is there:
# `a << :q` stored 0. The store raises, as one of a String does.
#: (Array[Integer]) -> Array[Integer]
def put(a)
  a << :q
  a
end
#: (Array[Integer]) -> Array[Integer]
def set(a)
  a[0] = true
  a
end
#: (Array[Float]) -> Array[Float]
def ins(a)
  a.unshift(:z)
  a
end
begin; p put([1, 2]); rescue TypeError => e; puts e.message; end
begin; p set([1, 2]); rescue TypeError => e; puts e.message; end
begin; p ins([1.5]); rescue TypeError => e; puts e.message; end
