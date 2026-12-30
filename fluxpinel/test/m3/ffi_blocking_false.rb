# A C function with `blocking: false` keeps the lock of the interpreter: the values, the errors and the calls from
# compiled code are those of any other function.

module Lib
  ffi_func :strlen, [:str], :size_t, blocking: false
  ffi_func :abs, [:int], :int, blocking: false
  ffi_func :fabs, [:double], :double, blocking: false
  ffi_func :toupper, [:int], :int, blocking: true
  ffi_func :tolower, [:int], :int
end

def err
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

def all(s, i, d) = [Lib.strlen(s), Lib.abs(i), Lib.fabs(d), Lib.toupper(i.abs), Lib.tolower(i.abs)]

100.times do |i|
  r = all("a" * i, -i, -i / 2.0)
  p r if i % 33 == 0
end
err { Lib.strlen(5) }
err { Lib.abs("x") }
err { Lib.abs }
err { Lib.abs(1, 2) }
p Lib.abs(-2147483647), [1, -2].map { |x| Lib.abs(x) }
p [1, 2, 3].map { |k| Thread.new { 200.times.sum { |i| Lib.abs(-i * k) } } }.map(&:value)
