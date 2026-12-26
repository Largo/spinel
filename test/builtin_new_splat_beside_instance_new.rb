# A constructor on a class held in a variable, its list spread, beside a class and a module with an instance method
# named new: `File.new(*a)` never reaches those, and each builtin class's arm spreads the list by its count.
class Maker
  def new(path) = "made #{path}"
end
module Fresh
  def new = dup
end
class Conn
  include Fresh
  attr_reader :sig, :args
  def self.new(sig, *args)
    made = allocate
    made.send(:initialize, sig, *args)
    made
  end

  def initialize(sig, *args)
    @sig = sig
    @args = args
  end
end
class Sub < Conn; end

def make(klass, sig, *args) = klass.new(sig, *args)

p Maker.new.new("a")
made = make(Sub, 1, 2, 3)
p made.sig, made.new.args, make(Conn, 1).args
text = make([Sub, String][1], "text")
p text
file = make([Sub, File][1], __FILE__, "r")
p file.gets
file.close
begin
  make([Sub, File][1], "no such file", "r")
rescue Errno::ENOENT => e
  puts e.message
end
p make([Sub, Regexp][1], "a b", Regexp::EXTENDED)
