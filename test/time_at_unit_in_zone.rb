# Time.at with a count, the unit of it and a zone: the unit scales the count.
t = Time.at(1700000000, 123456789, :nsec, in: "+05:30")
p t, t.nsec, t.to_i, t.utc_offset
t = Time.at(1700000000, 123456789, :nsec)
p t.nsec, t.to_i
t = Time.at(1700000000, 123456, :usec, in: "UTC")
p t, t.nsec
t = Time.at(1700000000, 123, :millisecond, in: "-03:00")
p t, t.nsec
t = Time.at(1700000000, 5, in: "UTC")
p t, t.nsec
def at(a, b, u, z) = Time.at(a, b, u, in: z)
t = at(1700000000, 1500, %i[usec nsec millisecond][ARGV.size + 1], "+01:00")
p t, t.nsec
t = Time.at(1700000000, 1.5, in: "UTC")
p t.nsec
t = Time.at(1700000000, 1.25, :millisecond, in: "UTC")
p t.nsec
t = Time.at(1700000000, 5r/2, :usec, in: "UTC")
p t.nsec
begin
  Time.at(0, 1, :year, in: "UTC")
rescue ArgumentError => e
  p e.message
end
