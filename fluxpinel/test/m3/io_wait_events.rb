# IO#wait with events, and the constants of the events
require "socket"
def t; p yield; rescue Exception => e; puts "#{e.class} #{e.message}"; end
r, w = IO.pipe
a, b = UNIXSocket.pair
t { [IO::READABLE, IO::PRIORITY, IO::WRITABLE] }
t { r.wait_readable(0.01) }
t { w.wait_writable(0.01) == w }
t { r.wait(0.01) }
t { r.wait(IO::READABLE, 0.01) }
t { w.wait(IO::WRITABLE, 0) }
t { a.wait(IO::READABLE | IO::WRITABLE, 0) }
t { b.write("x"); a.wait(IO::READABLE | IO::WRITABLE | IO::PRIORITY, nil) }
t { a.wait(IO::READABLE, 0) }
t { a.wait(0, :read) == a }
t { a.wait(0.1, :write) == a }
t { a.wait(0) == a }
t { s = BasicSocket.for_fd(a.fileno); s.autoclose = false; [s.wait_readable(0) == s, s.wait_writable(0) == s, s.wait(IO::READABLE, 0)] }
t { a.wait(0, 1) }
t { r.wait(0, 0) }
