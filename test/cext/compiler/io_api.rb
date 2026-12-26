require_relative 'io_api'
require 'socket'
require 'tmpdir'

class Wrapper
  def initialize(io) = @io = io
  def to_io = @io
end
class Numbered
  def fileno = 42
end
def tried
  p yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end

C = CextIO
r, w = IO.pipe
a, b = UNIXSocket.pair
p C.fd(r) == r.fileno, C.fd(w) == w.fileno, C.fd(a) == a.fileno, C.fd(Wrapper.new(b)) == b.fileno
p C.descriptor(r) == r.fileno, C.descriptor(Numbered.new), C.fd($stdout), C.descriptor($stdin)
p C.modes(r), C.modes(w), C.modes(a)
p C.check(r, false), C.check(w, true), C.check(a, false), C.check(a, true)
tried { C.check(r, true) }
tried { C.check(w, false) }
p C.check_io(r), C.check_io(Wrapper.new(r)) == r, C.check_io(5)
p C.closed(r), C.path(r), C.path($stderr)
[5, nil, "text", Object.new, Numbered.new].each { |v| tried { C.fd(v) } }
[5, nil, Object.new].each { |v| tried { C.descriptor(v) } }

IN = 1
OUT = 4
p C.wait_fd(r, IN, 0), C.wait_fd(w, OUT, 0), C.wait_fd(a, IN | OUT, 0.01)
p C.wait_io(r, IO::READABLE, 0.01), C.wait_io(w, IO::WRITABLE, nil), C.wait_io(a, IO::READABLE | IO::WRITABLE, 1)
w << "x"
b << "y"
w.flush
p C.wait_fd(r, IN, nil), C.wait_fd(a, IN | OUT, 5r), C.wait_io(r, IO::READABLE, 1)
p C.wait_bad
tried { C.wait_fd(r, IN, -1) }
tried { C.wait_fd(r, IN, "1") }
p C.maybe_other(r), C.wait_errno(w)
tried { C.wait_closed }

p C.nonblock(r), C.nonblock(a)
p C.read_some(r, 1), C.read_some(a, 1)
tried { C.read_some(r, 0.01) }
r.timeout = 0.01
tried { C.read_some(r, nil) }
r.timeout = nil
later = Thread.new { sleep 0.05; w << "later"; w.flush }
p C.read_some(r, nil)
later.join
w << "by Ruby\n"
p r.gets
later = Thread.new { sleep 0.05; b << "line\n" }
p a.gets
later.join
b.close
p C.wait_fd(a, IN, 1), C.read_some(a, 1)

p C.own_pipe
w.close
p C.closed(w)
tried { C.fd(w) }
tried { C.descriptor(w) }
tried { C.wait_io(w, IO::WRITABLE, 0) }
Dir.mktmpdir do |dir|
  path = File.join(dir, "file")
  p C.calls(path), File.read(path)
  File.open(path, "a") do |f|
    p C.modes(f), C.path(f) == path
    C.stdio(f, "from C\n")
    f << "from Ruby\n"
  end
  p File.read(path)
end
