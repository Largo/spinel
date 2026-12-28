# gem: strptime 0.2.5
require "strptime"
ENV["TZ"] = "Asia/Tokyo"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

iso = Strptime.new("%Y-%m-%dT%H:%M:%S%z")
["2015-12-25T12:34:56+09", "2015-12-25T12:34:56+0900", "2015-12-25T12:34:56-03:30", "2015-12-25T12:34:56Z", "2016-02-29T23:59:60+00:00",
 "0001-01-01T00:00:00Z", "9999-12-31T23:59:59Z", "-001-01-01T00:00:00Z", "1969-12-31T23:59:59Z", "2015-1-2T3:4:5+0"].each do |s|
  try(s) { t = iso.exec(s); [t, t.to_i, t.utc_offset, t.utc?, t.nsec] }
  try("#{s} i") { iso.execi(s) }
end
["", "2015-13-25T12:34:56Z", "2015-12-32T12:34:56Z", "2015-12-25 12:34:56Z", "2015-12-25T24:00:00Z", "2015-12-25T12:60:00Z", "2015-12-25T12:34:61Z", "x"].each do |s|
  try("no match #{s}") { iso.exec(s) }
  try("no match #{s} i") { iso.execi(s) }
end
try("source") { [iso.source, iso.source.frozen?, iso.class, Strptime::VERSION] }

try("fraction") { t = Strptime.new("%Y-%m-%d %H:%M:%S.%N %z").exec("2015-12-25 12:34:56.789 +0000"); [t.nsec, t.usec, t] }
try("nine digits") { Strptime.new("%Y %N").exec("2001 123456789").nsec }
try("local") { t = Strptime.new("%Y-%m-%d %H:%M:%S").exec("2015-12-25 12:34:56"); [t, t.to_i, t.utc_offset] }
try("local date") { t = Strptime.new("%Y-%m-%d").exec("2015-07-01"); [t, t.hour] }
try("year only") { Strptime.new("%Y").exec("1999") }
try("two digits") { %w[00 68 69 99].map { |y| Strptime.new("%y").exec(y).year } }
try("months") { p = Strptime.new("%d/%b/%Y:%H:%M:%S %z"); %w[Jan feb MAR April may June Jul August sep October Nov december].map { |m| p.exec("10/#{m}/2020:13:55:36 +0200").month } }
try("month names") { [Strptime.new("%B %e %Y").exec("October 9 2020"), Strptime.new("%h %d, %Y").exec("Oct 09, 2020")] }
try("spaces") { [Strptime.new("%Y %m").exec("2020   \t 3"), Strptime.new("%Y%n%m").exec("2020\n4"), Strptime.new("%Y%m").exec("202005")] }
try("time of day") { t = Strptime.new("%H:%M").exec("12:34"); [t.hour, t.min, t.sec] }
try("second only") { Strptime.new("%S").exec("07").sec }
try("text") { Strptime.new("at %Y o'clock").execi("at 2000 o'clock") }
["%A", "%Q", "%", "%!", "%Y-%p", "%j"].each { |f| try("format #{f}") { Strptime.new(f) } }
try("null byte") { Strptime.new("%Y\0%m") }
try("format type") { Strptime.new(1) }
try("no format") { Strptime.new }
try("string type") { iso.exec(20) }
try("to_str") { o = Object.new; def o.to_str = "2015-12-25T12:34:56Z"; iso.execi(o) }
try("allocate") { Strptime.allocate.exec("2020") }
try("own class") { c = Class.new(Strptime) { def day(s) = exec(s).day }; c.new("%Y-%m-%d").day("2020-02-03") }

gen = Strftime.new("%Y-%m-%dT%H:%M:%S%z")
times = [Time.at(0, in: "+09:00"), Time.utc(2020, 2, 29, 1, 2, 3), Time.new(1999, 12, 31, 23, 59, 58, "-03:30"), Time.at(1_600_000_000, 123_456_789, :nsec, in: "+00:00"), Time.utc(9999, 12, 31)]
times.each { |t| try("strftime #{t}") { [gen.exec(t), gen.exec(t) == t.strftime("%Y-%m-%dT%H:%M:%S%z")] } }
["%H", "%L", "%M", "%N", "%S", "%Y", "%d", "%b", "%m", "%y", "%z", "[%d/%b/%Y:%H:%M:%S.%L %z] plain", "plain", ""].each do |f|
  try("strftime #{f}") { g = Strftime.new(f); times.map { |t| g.exec(t) } }
end
try("strftime source") { [gen.source, gen.source.frozen?, gen.exec(times[1]).encoding, gen.exec(times[1]).frozen?] }
try("epoch") { [gen.execi(0), gen.execi(1_600_000_000), gen.execi(-1), gen.execi(1_600_000_000.75), Strftime.new("%S.%N").execi(1.25), Strftime.new("%S.%N").execi(Rational(5, 4))] }
["%A", "%Q", "%"].each { |f| try("strftime format #{f}") { Strftime.new(f) } }
try("strftime of a string") { gen.exec("x") }
try("strftime of nil") { gen.exec(nil) }
try("strftime type") { Strftime.new(nil) }
try("many") { (0...2000).count { |i| s = gen.exec(Time.at(i * 86_399, in: "+00:00")); iso.execi(s) == i * 86_399 } }
