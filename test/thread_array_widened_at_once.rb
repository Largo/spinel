# Several threads each store a String into one Array of Integers: it becomes
# a general Array once, no store is lost, and the collector ends its mark.
ROWS = (0...4000).map { |a| (0...1).map { |b| [a, a + b + 1, a * a, 7] } }
def give(row, i, n)
  row[i] = "held" * (4 + n)
  row.size
end
g = ROWS[0]
give(g[0], 1, 1)
lock = Mutex.new
ready = 0
ts = 4.times.map do |t|
  Thread.new do
    lock.synchronize { ready += 1 }
    Thread.pass until ready == 4
    n = 0
    4000.times { |i| n += give(ROWS[i][0], t, t) }
    n
  end
end
p ts.map(&:value)
GC.start
p ROWS.map { |r| (0...4).count { |t| r[0][t].size == 16 + 4 * t } }.sum
