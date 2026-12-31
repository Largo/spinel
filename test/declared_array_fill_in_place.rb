# fill on an Array declared as one kind stores its nils and values in that
# Array: it filled a copy of the general kind where the value was a nil.
#: (Array[String]) -> untyped
def strings(s) = s.fill(nil)
#: (Array[Integer]) -> untyped
def numbers(s) = s.fill(nil, 1, 3)
#: (Array[Float]) -> untyped
def floats(s) = s.fill { nil }
#: (Array[String]) -> untyped
def empty_block(s) = s.fill { }
#: (Array[String]) -> untyped
def same_kind(s) = s.fill { |i| next "z" if i == 0; i.to_s }
#: (Array[String]) -> untyped
def map_to_nil(s) = s.map! { |x| x == "a" ? nil : x }
a = ["a", "c"]
p strings(a), a, strings(a).equal?(a)
a = [3, 4]
p numbers(a), a
a = [0.5, 1.5]
p floats(a), a
a = ["a", "c"]
p empty_block(a), a
a = ["a", "c"]
p same_kind(a), a
a = ["a", "c"]
p map_to_nil(a), a
