# spinel: not-cruby -- an Array declared as one kind raises TypeError where CRuby stores the value (docs/limitations.md)
# fill filled a copy, so the Array kept its elements; map! stored nil, "" or a
# cut number, or the C did not build.
#: (Array[String]) -> untyped
def s1(s) = s.fill(1)
#: (Array[String]) -> untyped
def s2(s) = s.fill { |i| next 1 if i == 0; "b" }
#: (Array[String]) -> untyped
def s3(s) = s.fill { |i| [1, "a"][s.size - 2] }
#: (Array[String]) -> untyped
def s4(s) = s.map! { |x| 1 }
#: (Array[String]) -> untyped
def s5(s) = s.map! { |x| :a }
#: (Array[String]) -> untyped
def s6(s) = s.map! { |x| next 1 if x == "a"; "b" }
#: (Array[String]) -> untyped
def s7(s) = s.map! { |x| [1, "a"][s.size - 2] }
#: (Array[String]) -> untyped
def s8(s) = s.map!.with_index { |x, i| i }
#: (Array[String]) -> untyped
def s9(s) = s.map!(&:to_sym)
#: (Array[Integer]) -> untyped
def i1(s) = s.fill("b")
#: (Array[Integer]) -> untyped
def i2(s) = s.fill { 1.5 }
#: (Array[Integer]) -> untyped
def i3(s) = s.map! { |x| 1.5 }
#: (Array[Integer]) -> untyped
def i4(s) = s.map! { |x| x == 3 }
#: (Array[Integer]) -> untyped
def i5(s) = s.map!(&:to_s)
#: (Array[Float]) -> untyped
def f1(s) = s.fill(:a)
#: (Array[Float]) -> untyped
def f2(s) = s.map! { |x| "b" }
def try(a)
  yield a
  puts "no error: #{a}"
rescue TypeError => e
  puts "#{e.message.sub(/:.*/, "")}; #{a}"
end
try(["a", "c"]) { |a| s1(a) }
try(["a", "c"]) { |a| s2(a) }
try(["a", "c"]) { |a| s3(a) }
try(["a", "c"]) { |a| s4(a) }
try(["a", "c"]) { |a| s5(a) }
try(["a", "c"]) { |a| s6(a) }
try(["a", "c"]) { |a| s7(a) }
try(["a", "c"]) { |a| s8(a) }
try(["a", "c"]) { |a| s9(a) }
try([3, 4]) { |a| i1(a) }
try([3, 4]) { |a| i2(a) }
try([3, 4]) { |a| i3(a) }
try([3, 4]) { |a| i4(a) }
try([3, 4]) { |a| i5(a) }
try([0.5, 1.5]) { |a| f1(a) }
try([0.5, 1.5]) { |a| f2(a) }
