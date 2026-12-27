require_relative 'waits'

# A program with one thread: a signal runs its trap, or raises, while C waits, and the wait goes on after a trap.
class Out < StandardError; end
def signal(name)
  parent = $$
  fork { sleep 0.1; Process.kill(name, parent); exit!(0) }
end
def wait(name, io)
  case name
  when :wait_fd then Waits.wait_fd(io, 3)
  when :wait_urgent then Waits.wait_urgent(io, 3)
  when :wait_io then Waits.wait_io(io, 3)
  when :maybe_wait then Waits.maybe_wait(io, 3)
  when :select then Waits.select([io, $other], 3)
  when :nap then Waits.nap(io, 3)
  when :check_ints then Waits.check_ints(io, 3)
  end
end
WAITS = [:wait_fd, :wait_urgent, :wait_io, :maybe_wait, :select, :nap, :check_ints]

r, w = IO.pipe
$other, $other_end = IO.pipe
trap("USR2") { raise Out, "from the trap" }
WAITS.each do |name|
  child = signal("USR2")
  p [name, wait(name, r)]
rescue Out => e
  puts "#{name}: #{e.message}"
ensure
  Process.wait(child)
end
WAITS.each do |name|
  child = signal("TERM")
  p [name, wait(name, r)]
rescue SignalException => e
  puts "#{name}: #{e.class} #{e.message}"
ensure
  Process.wait(child)
end

order = []
trap("USR1") { order << :trap; w << "x"; w.flush }
child = signal("USR1")
order << Waits.wait_fd(r, 3)
Process.wait(child)
p order, r.readpartial(9)
child = signal("USR1")
p Waits.select([r, $other], 3), r.readpartial(9)
Process.wait(child)
child = spawn("sleep 0.1; echo late", out: w)
p Waits.wait_readable(r), r.gets
Process.wait(child)

p Waits.schedule
p Waits.current.class, Waits.current.equal?(Waits.current)
p Waits.store(:waits, [1]), Waits.store(:waits, nil)
