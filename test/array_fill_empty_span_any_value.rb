# fill stores nothing over an empty span, so a value the Array's elements are declared not to be is no error
#: (Array[Integer], untyped) -> untyped
def none(a, v) = a.fill(v, 0, 0)
#: (Array[Integer]) -> untyped
def symbol(a) = a.fill(:x, 0, 0)
#: (Array[Integer]) -> untyped
def past(a) = a.fill(1.5, 5, 0)
#: (Array[Integer]) -> untyped
def after(a) = a.fill(:x, 5)
#: (Array[Integer]) -> untyped
def range(a) = a.fill("s", 0...0)
#: (Array[Float]) -> untyped
def float(a) = a.fill(:x, 1, 0)
#: (Array[String]) -> untyped
def string(a) = a.fill(3, 1, 0)
#: (Array[Integer]) -> untyped
def all(a) = a.fill(:x)

p none([1], :x), none([1], "s"), none([1], 7), symbol([1]), past([1]), after([1]), range([1])
p float([1.5]), string(["a"]), all([1].clear)
begin; all([1].freeze); rescue => e; p e.class; end

#: (Array[Integer], untyped) -> untyped
def one(a, v) = a.fill(v, 0, 1)
p one([1, 2], 7), one([1, 2], [3, "x"][0])

# (the value and the span are evaluated in order)
def say(x) = (p x; x)
p [1].fill(say(2), say(0), say(0))
