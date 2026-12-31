# spinel: int64
# The proof of a counter without a loop condition over it counts steps: 2**52
# take days. So the C compiler has to take them, and may not put their sum in
# the loop's place, which is past the word at once: the additions of a small
# step are the kept form, and one of a larger step has its check, also in a
# block of an Integer's or a Range's turns. An operation of a method that calls
# itself is kept too: without it 1 + deep(n + 1) becomes a loop.
# absent: sp_int_rg
# present: sp_int_rg_kept
# present: sp_int_add
def pairs(n)
  c = 0
  n.times { n.times { c += 200 } }
  c
end
def larger(n)
  c = 0
  n.times { n.times { c += 1_000_000 } }
  c
end
def rec(n, acc) = n == 0 ? acc : rec(n - 1, acc + 200)
def deep(n) = n < 0 ? 0 : 1 + deep(n + 1)
puts pairs(1000), larger(1000), rec(10, 0)
begin
  deep(1)
rescue SystemStackError => e
  puts e.class
end
