# SIGTERM and SIGINT with no trap raise in the main thread, wherever it waits,
# and never in another one
require "socket"
$stdout.sync = true
def check(name, sig = :TERM)
  q = Queue.new
  busy = Thread.new { loop { sleep 0.001; 200.times(&:to_s) } }
  idle = Thread.new { sleep }
  killer = Thread.new { sleep 0.15; Process.kill(sig, Process.pid) }
  begin
    yield q, idle
    puts "#{name}: returned"
  rescue SignalException => e
    puts "#{name}: #{e.class} #{e.message.inspect} main=#{Thread.current == Thread.main} others=#{[busy.alive?, idle.alive?]}"
  end
  killer.join
  [busy, idle].each { |t| t.kill.join }
end
check("join") { |_, idle| idle.join }
check("value") { |_, idle| idle.value }
check("queue") { |q, _| q.pop }
check("sleep") { sleep 10 }
check("sleep INT", :INT) { sleep 10 }
check("compute") { loop { 10.to_s } }
check("mutex") { |_, _| m = Mutex.new; Thread.new { m.synchronize { sleep } }; sleep 0.02; m.synchronize { } }
r, w = IO.pipe
check("read") { r.read(1) }
check("select") { IO.select([r]) }
srv = TCPServer.new("127.0.0.1", 0)
check("accept") { srv.accept }

# only sleepers, and what runs at the end of the program
r, w = IO.pipe
pid = fork do
  at_exit { w << "at_exit" }
  Thread.new { sleep }
  begin
    w << "up "
    sleep 10
  ensure
    w << "ensure "
  end
end
w.close
r.readpartial(3)
Process.kill(:TERM, pid)
_, st = Process.wait2(pid)
p r.read, st.termsig, st.exitstatus
