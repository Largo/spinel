# An endless recursion raises SystemStackError also where its additions need
# no overflow check (src/analyze_range.c): without them the C compiler makes a
# loop of `1 + deep(n + 1)`, and leaves out a call whose value nothing reads.
def one_plus(n)
  return 0 if n < 0
  1 + one_plus(n + 1)
end
def plus_one(n) = (n < 0 ? 0 : plus_one(n + 1)) + 1
def by_two(n) = n < 0 ? 0 : 1 + by_one(n + 1)
def by_one(n) = n < 0 ? 0 : by_two(n + 1) + 1
def wrapped(n) = n < 0 ? 0 : 1 + wrapped((n + 1) & 7)
def check(what)
  yield
  puts "#{what}: came back"
rescue SystemStackError => e
  puts "#{what}: #{e.class}"
end
check("1 + f") { one_plus(1) }
check("f + 1") { plus_one(1) }
check("two methods") { by_two(1) }
check("masked") { wrapped(1) }
