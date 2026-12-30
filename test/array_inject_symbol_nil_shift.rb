# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# inject and reduce given an operator's name call it on each element as
# CRuby does: a nil in an Integer or a Float Array raises what the operator
# raises for it (it was added as 0), and a shift takes any count, a negative
# one and one past the word's width too (`[1, 70].inject(:<<)` was 64).
def try
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

# the nil is the second operand
a = [3, 1]
a[3] = 5
try { a.inject(:+) }
try { a.inject(10, :+) }
try { a.reduce(:-) }
try { a.inject(:*) }
try { a.inject(:|) }
try { a.inject(:<<) }

# the nil is the first, and with nothing after it the answer
b = [1]
b.clear
b[1] = 4
try { b.inject(:+) }
try { b.inject(:-) }
try { b.inject(2, :+) }
b.pop
p b
try { b.inject(:+) }

# a Float Array
f = [1.5, 2.5]
f[3] = 5.0
try { f.inject(:+) }
try { f.inject(1.0, :*) }

# without the nils
a.compact!
f.compact!
try { a.inject(:+) }
try { a.inject(2, :*) }
try { f.reduce(:+) }

# shifts
try { [1, 40].inject(:<<) }
try { [1 << 40, 70].inject(:>>) }
try { [-5, 70].inject(:>>) }
try { [5, -2].inject(:<<) }
try { [5, -2].inject(:>>) }
try { [3, 2, 1].inject(1, :<<) }

# the operator's name known only at run time
[:+, :*, :-].each { |op| try { a.inject(op) } }
c = [3, 1]
c[3] = 5
[:+, :*, :-].each { |op| try { c.inject(op) } }
