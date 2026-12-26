require_relative 'written'
require 'stringio'

s = Written::Sink.new
p((s << "one" << :two << 3).equal?(s), s.all)
class Both
  def to_s = "to_s"
  def to_str = "to_str"
end
class Listed
  def to_ary = [1, [nil, "x\n"]]
end
s = Written::Sink.new
p s.puts, s.puts("a", "b\n", "", nil, 1.5, :sym, [], [[1, 2], ["c\n"]], Both.new, Listed.new)
p s.all
loop_ = [1]
loop_ << loop_
s = Written::Sink.new
s.puts(loop_)
p s.all
s = Written::Sink.new
p s.print("a", 1, nil), s.printf("%05.1f|%s\n", 2.25, "x"), s.printf("plain")
p s.all
begin
  s.printf
rescue ArgumentError => e
  p e.message
end

# the program's own classes, one of whose write takes one argument
class One
  attr_reader :got
  def initialize = @got = []
  def write(text) = @got << text
end
class Many
  attr_reader :got
  def initialize = @got = []
  def write(*texts) = @got << texts
end
[One.new, Many.new].each do |io|
  Written.put(io)
  Written.put(io, "a", ["b\n", 3])
  Written.print(io, "x", "y")
  Written.format(io, "%d%%", 5)
  p Written.add(io, "z").equal?(io), io.got
end
io = StringIO.new
Written.put(io, "in memory", [1, [2]])
Written.add(io, "tail")
p io.string
$stdout.write("before\n")
Written.put($stdout, "gr\u00fcn", nil)
Written.print($stdout, "p", "q", "\n")
Written.format($stdout, "%s-%s\n", 1, 2)
Written.add($stdout, "end\n")
