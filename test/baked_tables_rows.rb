# Tables of rows that stay typed arrays of typed arrays (no whole-table
# inspect makes them general Arrays) are data of the program as well
# (docs/internals/baked-tables.md): the rows are grown, shrunk and replaced
# as any rows are.
# spinel: gc-minor
# spinel: gc-stress
R = [[1, 2], [3, 4]]
F = [[1.5, 2.5], [3.5]]
G = (0...4).map { |y| (0...3).map { |x| y * 3 + x } }
s = 0
R.each { |r| s += r[0] }
t = 0.0
F.each { |r| t += r[0] }
puts s, t, R[1][1], F[1][0], G[3][2], G.size
R[0][1] = 20
R[1] << 7
R << [8, 9]
F[0] << 0.25
F.each { |r| r[0] = r[0] * 2 }
R.each { |r| puts r.sum }
F.each { |r| puts r.sum }
puts R.size, F.size, R[2][1]
40.times { |i| R[0] << i; F[1] << i * 0.5 }
puts R[0].size, F[1].sum, R[0].last
R.pop
R.reverse!
puts R[0][2], R.frozen?
G.each { |r| r.rotate!(1) }
G[1].unshift(-1)
G[2].clear
G.each { |r| puts r.size, r.sum }
GC.start
junk = (0...500).map { |i| [i, i + 1] }
puts R.map { |r| r.size }.sum, junk.size, G[0][0], G[1][0]
