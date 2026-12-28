require_relative 'waits'
require 'timeout'

class Out < StandardError; end
OTHER, OTHER_END = IO.pipe
def wait(name, io, seconds = 3)
  case name
  when :wait_fd then Waits.wait_fd(io, seconds)
  when :wait_urgent then Waits.wait_urgent(io, seconds)
  when :wait_io then Waits.wait_io(io, seconds)
  when :maybe_wait then Waits.maybe_wait(io, seconds)
  when :select then Waits.select([io, OTHER], seconds)
  when :nap then Waits.nap(io, seconds)
  when :native_flag then Waits.native_flag(io, seconds)
  when :native_io then Waits.native_io(io, seconds)
  when :check_ints then Waits.check_ints(io, seconds)
  end
end
def ended(name)
  "#{name}: #{yield}"
rescue Timeout::Error, Out, IOError, SignalException => e
  "#{name}: #{e.class} #{e.message}"
end

# in a threaded program that has no thread yet
r, w = IO.pipe
child = spawn("sleep 0.1; echo late", out: w)
p Waits.wait_readable(r), r.gets
Process.wait(child)

# more threads than workers wait for what main writes
FOR_INPUT = [:wait_fd, :wait_io, :maybe_wait, :select]
pipes = Array.new(40) { IO.pipe }
threads = pipes.each_with_index.map { |(input, _), i| Thread.new { [wait(FOR_INPUT[i % 4], input), input.gets.to_i] } }
sleep 0.1
pipes.each_with_index { |(_, output), i| output << "#{i}\n"; output.flush }
p threads.map(&:value)
child = spawn("sleep 0.1; echo later", out: w)
p Waits.wait_readable(r), r.gets
Process.wait(child)

names = [*FOR_INPUT, :wait_urgent, :nap, :check_ints]
names += [:native_flag, :native_io] unless ENV['SPINEL_WORKERS'] == '1'   # (main holds the one worker meanwhile)
main = Thread.current
names.each do |name|
  puts ended(name) { Timeout.timeout(0.05) { wait(name, r) } }
  puts Thread.new { ended(name) { Timeout.timeout(0.05) { wait(name, r) } } }.value
  sender = Thread.new { sleep 0.05; main.raise(Out, "raised") }
  puts ended(name) { wait(name, r) }
  sender.join
  log = []
  killed = Thread.new { begin; wait(name, r); ensure; log << :ensured; end }
  sleep 0.05
  killed.kill
  p killed.join(2).equal?(killed), log
end

# what a mask holds waits for the end of its block, and the C wait for its own end
sender = Thread.new { sleep 0.05; main.raise(Out, "held") }
puts ended(:masked) { Thread.handle_interrupt(Out => :never) { log = []; log << wait(:wait_fd, r, 0.2); puts log.inspect } }
sender.join

closed, = IO.pipe
closer = Thread.new { sleep 0.05; closed.close }
puts ended(:closed) { wait(:wait_io, closed, 3) }
closer.join

trap("USR2") { raise Out, "from the trap" }
%w[USR2 TERM].each do |signal|
  [:wait_fd, :select, :nap].each do |name|
    sender = Thread.new { sleep 0.05; Process.kill(signal, $$) }
    puts ended(name) { wait(name, r) }
    sender.join
  end
end
# a loop in C that checks for interrupts lets other threads run, in C too
order = []
other = Thread.new { Waits.schedule; order << :other }
wait(:check_ints, r, 0.5)
order << :main
other.join
p order
p Thread.new { Waits.schedule }.value, Waits.current == Thread.current, Thread.new { Waits.current == Thread.current }.value
w.close
p Waits.wait_readable(r), r.gets
