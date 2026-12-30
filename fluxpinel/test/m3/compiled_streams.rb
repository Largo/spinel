# Compiled code: the methods of a File, a pipe and $stdout, whose lookup a call keeps.
require "tempfile"
require "socket"

def lines(f) = (r = []; while (l = f.gets); r << l; end; r)
def each_l(f) = (r = []; f.each_line { |l| r << l }; r)
def each_x(f) = (r = []; f.each { |l| break if l == "b\n"; r << l.chomp }; r)
def each_c(f, **k) = (r = []; f.each_line(**k) { |l| r << l }; r)
def each_a(f, *a) = (r = []; f.each_line(*a) { |l| r << l }; r)
def state(f) = [f.pos, f.eof?, f.lineno, f.closed?, f.sync, f.path.class, f.size, f.tty?]
def out(f, x) = [f.write(x), f.print(x), f << x, f.puts(x), f.putc("c"), f.flush].map { |v| v.equal?(f) ? :self : v }
def err = (yield; nil) rescue [$!.class, $!.message]
def rd(f) = f.read
def ch(f) = [f.getc, f.getbyte, f.readline]
def op(o, x) = (o << x)

path = File.join(Dir.tmpdir, "fx_streams_#{$$}")
r = nil
60.times do
  r = []
  File.open(path, "w") { |f| r << out(f, "a\n") << out(f, 5) << out(f, [1, [2]]) << out(f, nil) << f.pos }
  File.open(path) { |f| r << rd(f); f.rewind; r << lines(f).size << state(f); f.seek(3); r << rd(f).size }
  File.write(path, "a\nb\nc")
  File.open(path) do |f|
    r << lines(f) << f.gets; f.rewind
    r << each_l(f); f.rewind
    r << each_x(f) << f.pos; f.rewind
    r << each_c(f, chomp: true); f.rewind
    r << each_a(f, "b"); f.rewind
    r << each_a(f, 1); f.rewind
    r << each_a(f, "b", 1); f.rewind
    r << ch(f) << state(f)
    r << f.each_line.class << (err { f.each_line(0) { } }) << f.each_line { }.equal?(f)
    f.close
    r << f.closed? << err { lines(f) } << err { rd(f) } << err { out(f, 1) } << f.close
  end
  a, b = IO.pipe
  r << out(b, "pq\n") << b.close << rd(a) << a.closed? << a.tty?
  a.close
  r << op([1], 2) << op(3, 1) << op(+"s", "t")
end
r.each { |x| p x }
$stdout.puts "x", 1
$stdout << "y" << 2 << "\n"
$stdout.print "z", "\n"
p $stdout.write("w", "\n"), $stdout.fileno

# a method of the program for a File, for an IO, and for one of them
class File; def gets = $done ? nil : ($done = 1; "mine"); end
File.open(path) { |f| p lines(f) }
class File; remove_method :gets; end
File.open(path) { |f| p lines(f) }
class IO; def rd2 = read; alias old_read read; def read = old_read.upcase; end
File.open(path) { |f| p rd(f), f.rd2 }
class IO; alias read old_read; end
File.open(path) { |f| p rd(f) }
f = File.open(path)
def f.gets = super&.upcase
p lines(f)
f.close
s = File.stat(path)
p s.size, err { rd(s) }&.first
l = TCPServer.new("127.0.0.1", 0)
t = Thread.new { c = l.accept; r = lines(c); out(c, "ok"); c.close; r }
c = TCPSocket.new("127.0.0.1", l.addr[1])
out(c, "hi\n"); c.close_write
p rd(c), t.value
c.close
io = IO.popen(["cat", path])
p lines(io), io.close, $?.exitstatus
File.open(path) { |g| p lines(g), state(g) }
File.delete(path)
