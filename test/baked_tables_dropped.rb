# What a baked row comes to own on the heap goes when the program drops the
# row: the buffer it has grown into, and what a row that took another kind of
# value holds. The rows themselves are data of the program.
# the program's memory in MB, 0 where the system does not say
def memory
  return 0 unless File.exist?("/proc/self/status")
  File.read("/proc/self/status")[/VmRSS:\s+(\d+)/, 1].to_i / 1024
end

ROWS = (0...60).map { |a| (0...1).map { |b| [a, a + b + 1, a * a] } }
FLTS = (0...60).map { |a| [a * 0.5, a + 0.25] }
KEPT = (0...8).map { |a| (0...1).map { |b| [a, a * 3 + b] } }

# a value of another kind: the row holds a String from now on
def give(row, n)
  row[1] = "held" * (400_000 + n)
  row.size
end

# rows that grow far past their data, each dropped before the next
def use(rows)
  sum = 0
  while (r = rows.shift)
    k = 0
    while k < 20_000
      r << r[0] + k
      k += 1
    end
    sum += r.size
    r = nil
  end
  sum
end

def churn
  x = nil
  3000.times { |i| x = [i, i.to_s] }
  x
end

n = 0
KEPT.each { |g| n += give(g[0], n) }
GC.start
while (g = ROWS.shift)
  n += give(g[0], n)
  g = nil
  GC.start
end
puts n
churn
GC.start
# 60 Strings of 1.6 MB were given to rows, and 8 are held
puts memory < 70
# the ones still held are whole
p KEPT.map { |r| [r[0][0], r[0][1].size, r[0].size] }
p use(FLTS)
GC.start

# grown, kept, and grown again after a collection
GROW = (1..3).map { |i| [i] }
6.times do |round|
  GROW.each { |r| 500.times { |i| r << i * round } }
  churn
  GC.start
end
p GROW.map(&:size), GROW.map(&:sum)
# a row that left its table and lives on elsewhere
KEEP = [GROW.shift, GROW.pop]
GC.start
churn
GC.start
p KEEP.map(&:sum), GROW.map(&:sum)
KEEP.each { |r| r.concat(r) }
p KEEP.map(&:size)
