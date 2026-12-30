# The machine code of the interpreter is no map in the way of the heap of malloc, which grows up from the program: behind
# the start of the heap there is nothing for half a GB. (CRuby has no such map either.)
def count(n)
  i = 0
  i += 1 while i < n
  i
end
300.times { count(200) }

maps = File.readable?("/proc/self/maps") ? File.readlines("/proc/self/maps") : []
heap = maps.find { |l| l.include?("[heap]") }
if heap
  from = heap[/\A\h+/].hex
  code = maps.grep(/\A\h+-\h+ ..x. 0+ 00:00 0\s*\z/).map { |l| l[/\A\h+/].hex }
  p code.none? { |at| at >= from && at < from + (512 << 20) }
else
  p true
end
