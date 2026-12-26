# gem: hitimes 3.2.0
# (its extension went away in 3.0, so this is its Ruby only)
require "hitimes"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
def timed?(value) = value.is_a?(Float) && value >= 0.0 && value < 60.0

try("version") { [Hitimes::VERSION, Hitimes::Version::MAJOR] }
try("clock") { [Hitimes.clock_name, Hitimes.raw_instant.class, Hitimes.raw_instant <= Hitimes.raw_instant, Hitimes::NANOSECONDS_PER_SECOND] }
try("measure") { timed?(Hitimes.measure { 1 + 1 }) }
try("measure without a block") { Hitimes::Interval.measure }
try("module measure without a block") { Hitimes.measure }

try("fixed interval") { i = Hitimes::Interval.new(1_000_000_000, 3_500_000_000); [i.duration, i.to_f, i.to_seconds, i.length, i.started?, i.stopped?, i.running?, i.stop] }
try("new interval") { i = Hitimes::Interval.new; [i.started?, i.stopped?, i.running?, i.duration_so_far, i.start_instant, i.stop_instant] }
try("stop before start") { Hitimes::Interval.new.stop }
try("duration before start") { Hitimes::Interval.new.duration }
try("start stop") { i = Hitimes::Interval.new; [i.start, i.start, i.running?, timed?(i.duration), timed?(i.duration_so_far), timed?(i.stop), i.stop, i.running?, i.duration == i.duration] }
try("split") { i = Hitimes::Interval.now; n = i.split; [i.stopped?, n.running?, i.stop_instant == n.start_instant] }

s = Hitimes::Stats.new
try("empty") { s.to_hash }
[2.5, 1, 7.25, 3, -4].each { |v| try("update #{v}") { s.update(v) } }
try("stats") { [s.count, s.min, s.max, s.sum, s.sumsq, s.mean, s.rate, s.stddev.round(9)] }
try("to_hash") { s.to_hash.transform_values { |v| v.round(6) } }
try("to_hash of some") { [s.to_hash("min", "max"), s.to_hash(%w[count sum]), s.to_hash(:count)] }
try("to_json") { [s.to_json("min", "max", "count"), Hitimes::Stats.new.to_json("sum")] }
try("to_hash of none") { s.to_hash("median") }
try("not a number") { s.update("x") }
try("after that") { s.count }
try("mutexed") { [Hitimes::MutexedStats.equal?(Hitimes::Stats), Hitimes::Stats::STATS] }
try("threads") { t = Hitimes::MutexedStats.new; Array.new(4) { Thread.new { 500.times { |i| t.update(i) } } }.each(&:join); [t.count, t.sum, t.min, t.max] }

try("metric") { m = Hitimes::Metric.new(:name, "a" => 1); [m.name, m.additional_data, m.sampling_delta, m.sampling_start_time, m.sampling_stop_time, m.to_hash] }
try("metric data") { Hitimes::Metric.new("x", 3) }
try("utc") { m = Hitimes::Metric.new("x"); (m.utc_microseconds - Time.now.to_f * 1_000_000).abs < 60_000_000 }

vm = Hitimes::ValueMetric.new("sizes", "host" => "a")
[10, 20.5, 30].each { |v| try("measure #{v}") { timed?(vm.measure(v)) } }
try("value metric") { [vm.count, vm.min, vm.max, vm.mean.round(6), vm.stddev.round(6), vm.sum, vm.sumsq, vm.stats.rate.round(6)] }
try("value metric hash") { h = vm.to_hash; [h.keys, h["name"], h["additional_data"], h["count"], h["sum"], h["sampling_stop_time"] >= h["sampling_start_time"]] }

tm = Hitimes::TimedMetric.new("work")
try("timed metric") { [tm.running?, tm.stop, tm.split, tm.start, tm.running?, timed?(tm.split), tm.running?, timed?(tm.stop), tm.running?, tm.count] }
try("timed measure") { [tm.measure { :value }, tm.count, timed?(tm.duration), tm.duration == tm.sum] }
try("timed raise") { tm.measure { raise ArgumentError, "inside" } }
try("timed after") { [tm.count, tm.running?, tm.min <= tm.max, tm.rate > 0] }
try("timed hash") { tm.to_hash.keys }
try("timed now") { t = Hitimes::TimedMetric.now("n", "k" => 2); [t.running?, t.name, t.additional_data] }

tv = Hitimes::TimedValueMetric.new("lines")
try("timed value") { [tv.running?, tv.stop(3), tv.split(3), tv.start, timed?(tv.split(4)), timed?(tv.stop(6)), tv.unit_count, tv.measure(5) { "r" }, tv.unit_count, tv.rate > 0, timed?(tv.duration)] }
try("timed value stats") { [tv.value_stats.to_hash("count", "min", "max", "sum"), tv.timed_stats.count] }
try("timed value hash") { h = tv.to_hash; [h.keys, h["timed_stats"].keys, h["value_stats"].keys, h["unit_count"]] }
try("timed value now") { Hitimes::TimedValueMetric.now("n").running? }
try("error") { [Hitimes::Error.superclass, Hitimes::Interval.new.respond_to?(:calculate_duration)] }
try("paths") { [File.basename(Hitimes::Paths.lib_path("hitimes", "stats.rb")), Hitimes::Paths.root_dir.end_with?("/"), Hitimes::Paths.sub_path("a", "b").end_with?("/a//b") || Hitimes::Paths.sub_path("a", "b").end_with?("/a/b")] }
