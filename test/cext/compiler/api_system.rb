require_relative "api_system"
require "stringio"
Y = ApiSystem
ENV["TZ"] = "UTC"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
class Holder
  def to_io = $stdout
end
class Wrong
  def to_io = 5
end

try("time_new") { t = Y.time_new(1_700_000_000, 123_456); [t, t.usec, Y.time_new(-1, 0), Y.time_new(0, 2_500_000).to_r] }
try("time_nano_new") { t = Y.time_nano_new(1_700_000_000, 987_654_321); [t, t.nsec, Y.time_nano_new(5, 3_000_000_001).to_r] }
try("timespec_new") { [Y.time_timespec_new(1_700_000_000, 5, :utc), Y.time_timespec_new(1_700_000_000, 5, 3600), Y.time_timespec_new(1_700_000_000, 5, nil), Y.time_timespec_new(0, 0, -86_399)] }
try("timespec_new offset") { Y.time_timespec_new(0, 0, 86_400) }
try("timespec_new utc?") { [Y.time_timespec_new(0, 0, :utc).utc?, Y.time_timespec_new(0, 0, 0).utc?, Y.time_timespec_new(0, 0, 60).utc_offset] }
try("num_new") { [Y.time_num_new(5, nil), Y.time_num_new(5.5, nil).to_f, Y.time_num_new(5r / 2, 7200), Y.time_num_new(5, -3600)] }
try("utc_offset") { [Y.time_utc_offset(Time.at(0, in: "+09:00")), Y.time_utc_offset(Time.at(0).utc)] }
[0, 5, -5, 1.25, -1.25, 1.9999999999, 5r / 4, 2**40, 2**70, 1e30, Float::NAN, Float::INFINITY, nil, "5", Time.at(7, 8, :nsec), Time.at(-3, 500, :nsec)].each do |v|
  try("timespec #{v.inspect}") { Y.time_timespec(v) }
  try("timespec_interval #{v.inspect}") { Y.time_timespec_interval(v) }
  try("timeval #{v.inspect}") { Y.time_timeval(v) }
  try("interval #{v.inspect}") { Y.time_interval(v) }
end
try("now") { Y.timespec_now }

try("reg_new_str") { [Y.reg_new_str("a.c", 0), Y.reg_new_str("a", 1), Y.reg_new_str("a b", 2), Y.reg_new_str("a", 7), Y.reg_regcomp("x+")] }
try("reg_new_str bad") { Y.reg_new_str("a(", 0) }
try("reg_match") { [Y.reg_match(/b(.)/, "abcd"), Y.reg_match(/z/, "abc"), Y.reg_match(/\u65e5/, "a\u65e5")] }
try("reg_match nil") { Y.reg_match(/b/, nil) }
try("reg_match type") { Y.reg_match(/b/, 5) }
try("nth_match") { m = /(b)(x)?/.match("abc"); [0, 1, 2, 3, -1, -2, -9].map { |n| Y.reg_nth_match(n, m) } }
try("nth_match nil") { Y.reg_nth_match(0, nil) }
try("match_last") { [Y.reg_match_last(/(b)(c)?/.match("abd")), Y.reg_match_last(/(b)(d)?/.match("abd")), Y.reg_match_last(/b/.match("abd")), Y.reg_match_last(nil)] }
try("match parts") { m = /b(c)/.match("abcd"); [Y.reg_last_match(m), Y.reg_match_pre(m), Y.reg_match_post(m), Y.reg_last_match(nil), Y.reg_match_pre(nil), Y.reg_match_post(nil)] }
try("quote") { [Y.reg_quote("a.b*c"), Y.reg_quote("ab"), Y.reg_quote("\u65e5.")] }
try("options") { [Y.reg_options(/a/), Y.reg_options(/a/mix), Y.reg_options(Y.reg_new_str("a", 4))] }

try("marshal") { v = [1, "a", :b, {c: 2.5}, nil, 2**80]; d = Y.marshal_dump(v, nil); [d == Marshal.dump(v), d.encoding, Y.marshal_load(d) == v] }
try("marshal io") { io = StringIO.new; r = Y.marshal_dump([1, 2], io); [r.equal?(io), io.string] }
try("marshal bad") { Y.marshal_load("\x04\x09x") }

try("io_write") { io = StringIO.new; [Y.io_write(io, "abc"), Y.io_write(io, 55), io.string] }
try("io_puts") { io = StringIO.new; [Y.io_puts(io, "a", 1, [2, [3]]), Y.io_puts(io), Y.io_puts(io, nil), io.string] }
try("io_flush") { [Y.io_flush($stdout).equal?($stdout), Y.io_write($stdout, "out\n")] }
try("io_get_io") { [Y.io_get_io($stdout).equal?($stdout)] }
try("io_check_io") { [Y.io_check_io($stdout).equal?($stdout), Y.io_check_io(5), Y.io_check_io(Holder.new).equal?($stdout), Y.io_get_io(Holder.new).equal?($stdout)] }
try("io_check_io wrong") { Y.io_check_io(Wrong.new) }
try("io reading") do
  r, w = IO.pipe
  Y.io_addstr(w, "one\n")
  Y.io_print(w, "two", 3, "\n")
  Y.io_printf(w, "%03d %s\n", 7, "x")
  Y.io_write(w, "z")
  w.sync
  out = [Y.io_close(w), w.closed?]
  out << Y.io_gets(r) << Y.io_getbyte(r) << Y.io_eof(r) << Y.io_ungetbyte(r, 84) << Y.io_gets(r) << Y.io_binmode(r).equal?(r)
  out << Y.io_gets(r) << Y.io_ungetc(r, "y") << r.read << Y.io_eof(r) << Y.io_gets(r) << Y.io_getbyte(r)
  Y.io_close(r)
  out
end
try("io_get_io type") { Y.io_get_io(5) }
Y.p("shown\n")
Y.p([1, nil])
Y.p(nil)

try("thread") { t = Y.thread_create("arg"); [t.class, t.value] }
try("thread locals") { [Y.thread_locals, Thread.current[:some_local], Y.thread_locals] }
try("mutex") { Y.mutex }
try("mutex raise") { Y.mutex_raise(Mutex.new) }
try("mutex unlock") { Y.mutex_unlock(Mutex.new) }
try("mutex released") { m = Mutex.new; begin; Y.mutex_raise(m); rescue ArgumentError; end; m.locked? }
try("mutex sleep") { Y.mutex_sleep(Mutex.new, 0.01) }
try("mutex sleep type") { Y.mutex_sleep(Mutex.new, "x") }
try("nogvl") { Y.nogvl(5) }
try("native") { Y.native_thread }
try("gc") { Y.gc }
try("mark_maybe") { list = Array.new(50) { |i| Y.pair("n", i.to_s) }; GC.start; list.map(&:first).join }
try("memhash") { [Y.memhash("abc", "abc"), Y.memhash("abc", "abd")] }
Y.set_end_proc("first")
Y.set_end_proc("second")
at_exit { puts "at exit: ruby" }
puts "end"
