# Time.at with a unit for the second argument and a zone.
def try(what)
  r = yield
  puts "#{what}: #{r.inspect} #{r.nsec} #{r.utc_offset}"
rescue => e
  puts "#{what}: #{e.class}: #{e.message}"
end
S = 1_600_000_000
try("nsec") { Time.at(S, 123_456_789, :nsec, in: "+09:00") }
try("nanosecond") { Time.at(S, 5, :nanosecond, in: "UTC") }
try("usec") { Time.at(S, 1_500_000, :usec, in: "-03:30") }
try("microsecond") { Time.at(S, 7, :microsecond, in: 3600) }
try("millisecond") { Time.at(S, 1234, :millisecond, in: "+00:00") }
try("Float") { Time.at(S, 1.5, :millisecond, in: "+00:00") }
try("Rational") { Time.at(S, Rational(1, 2), :usec, in: "+00:00") }
try("Float seconds") { Time.at(1.25, 500, :millisecond, in: "+00:00") }
try("unit read") { [:nsec, :usec, "x"].each_with_index { |u, i| puts Time.at(S, 9, u, in: "UTC").nsec if i < 2 }; Time.at(0, in: "UTC") }
try("no unit") { Time.at(S, 1, :second, in: "UTC") }
try("a String") { Time.at(S, 1, "usec", in: "UTC") }
try("no zone") { Time.at(S, 1, :nsec, in: "nowhere") }
try("nil zone") { Time.at(S, 1, :nsec, in: nil).utc }
k = [Time, 1][0]
try("class value") { k.at(S, 123, :nsec, in: "+09:00") }
