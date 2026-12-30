# Exceptions: the classes, the methods that a call runs directly, and the backtrace, which is made when it is read.
require "monitor"
require "tempfile"

BASE = __LINE__
def lines(e) = e.backtrace.filter_map { |l| l[/exceptions\.rb:(\d+)/, 1] }.map { |l| l.to_i - BASE }.chunk_while { |x, y| x == y }.map(&:first)
def try(n = 2) = n.times.map { yield }.uniq.then { |r| r.size == 1 ? r[0] : r }

class Plain < StandardError; end
class Sub < Plain; end
class Given < StandardError
  attr_reader :a
  def initialize(a = nil) = (super; @a = a)
end
class Texts < StandardError
  def to_s = "text of #{self.class}"
end
class Says < StandardError
  def message = "says #{super}"
end
class Keyed < KeyError
  def initialize(k) = super("no #{k}", receiver: [:a, 1], key: k)
end

def caught
  yield
rescue Exception => e
  e
end

# the classes that take more than a message, and those that do not
p(try { caught { raise Plain }.then { |e| [e.class, e.message, e.is_a?(StandardError), e.instance_of?(StandardError)] } })
p(caught { raise Sub, "m" }.message, caught { raise Sub.new("n") }.message, caught { raise "s" }.class)
p(caught { raise Given, 5 }.a, caught { raise Given, 5 }.message, caught { raise Given }.message)
p(caught { raise Texts, "x" }.message, caught { raise Says, "x" }.message, caught { raise Says }.message)
p caught { raise Keyed.new(:b) }.then { |e| [e.message, e.key, e.receiver] }
p KeyError.new("k", receiver: 1, key: 2).then { |e| [e.message, e.receiver, e.key] }
p NameError.new("n", :nm).then { |e| [e.message, e.name] }
p NoMethodError.new("n", :nm, [1]).then { |e| [e.message, e.name, e.args] }
p FrozenError.new("f", receiver: "r").receiver
p SystemExit.new(3, "bye").then { |e| [e.status, e.message] }
p Errno::ENOENT.new("f").then { |e| [e.message, e.errno] }
p Class.new(Errno::EACCES).new("g").errno == Errno::EACCES::Errno
p SignalException.new("INT").then { |e| [e.message, e.signo] }
[[Plain, 1, 2], [ArgumentError, 1, 2], [NameError, 1, 2, 3]].each do |k, *a|
  k.new(*a)
rescue ArgumentError => e
  puts e.message
end
p Plain.new(nil).message, Plain.new("").message, Plain.new(12).message, StandardError.new([1]).message
p Class.new(StandardError).new("anon").message
anon = Class.new(StandardError)
e0 = caught { raise anon, "early" }
Late = anon
p e0.class, caught { raise Late, "late" }.class, e0.is_a?(Late)

# methods of the program on an exception, after the call was warm
def say(e) = [e.message, e.to_s, e.class, e.nil?, !e]
p try { say(Plain.new("w")) }
class Plain; def to_s = "own to_s"; end
p say(Plain.new("w")), say(Sub.new("w"))
class Sub; def message = "own message"; end
p say(Sub.new("w"))
class Plain; remove_method :to_s; end
p say(Plain.new("w")), say(Sub.new("w"))
s = Plain.new("single")
def s.message = "of the singleton"
p say(s), say(Plain.new("w"))
class Undef < StandardError; undef message; end
p(caught { say(Undef.new("u")) }.class)
module Shout; def message = super.upcase; end
class Texts; prepend Shout; end
p Texts.new.message
class StandardError; def blank? = :blank; end
p try { [Plain.new.blank?, ArgumentError.new.blank?, Given.new.blank?] }

# raise Klass with an exception or a new of the program
class Own < StandardError
  def self.exception(*a) = Plain.new("from exception #{a}")
end
p caught { raise Own, "x" }.message, caught { raise Own }.message
class News < StandardError
  def self.new(*a) = super("new #{a}")
end
p caught { raise News, "x" }.message
p caught { raise Class }.message, caught { raise 5 }.message

# the backtrace
def deep(n) = n.zero? ? raise(Plain, "deep") : deep(n - 1)
def ensured
  deep(1)
ensure
  1 + 1
end
def again
  deep(0)
rescue => e
  raise
end
def other
  deep(0)
rescue => e
  raise ArgumentError, "other"
end
p lines(caught { deep(2) }), lines(caught { ensured }), lines(caught { again })
e = caught { other }
p lines(e).first, lines(e.cause), e.backtrace.equal?(e.backtrace), e.backtrace.frozen?
p e.backtrace_locations.size == e.backtrace.size, e.backtrace_locations.map(&:to_s) == e.backtrace
e = caught { deep(1) }
p e.backtrace_locations.first.lineno - BASE, lines(e), e.backtrace.size == e.backtrace_locations.size
e = caught { deep(1) }
p lines(e.dup), lines(e.clone), e == e.dup, Marshal.load(Marshal.dump(e)).message
e.set_backtrace(["a", "b"])
p e.backtrace
p Plain.new.backtrace, Plain.new.backtrace_locations
e = caught { deep(1) }.freeze
p lines(e)
e = Plain.new("frozen").freeze
p caught { raise e }.equal?(e), e.backtrace
e = caught { Integer("z") }
p lines(e), e.backtrace.equal?(e.backtrace)
e = caught { [1].fetch(9) }
p lines(e), lines(caught { raise e })
p lines(caught { nil.zork }), lines(caught { eval("raise 'e'") })
e = caught { raise Plain, "given", ["x:1", "y:2"] }
p e.backtrace
class Traced < StandardError
  def set_backtrace(b) = (@n = b.size; super)
  def backtrace = super&.first(1)
  attr_reader :n
end
e = caught { raise Traced }
p lines(e), e.n.to_i > 0
t = Thread.new { raise Plain, "in a thread" }.tap { |x| x.report_on_exception = false }
e = caught { t.join }
p e.message, lines(e)
f = Fiber.new { deep(1) }
p lines(caught { f.resume }).first(2)
text = caught { deep(0) }.full_message(highlight: false)
p text.lines.size > 1, text[/deep \(Plain\)/]

# an exception that the first statements of a file raised, read once the file has run
file = Tempfile.create(["first", ".rb"])
file.write("begin\n  raise 'top'\nrescue => $top\nend\nclass InFile\n  begin\n    raise 'cls'\n  rescue => $cls\n  end\nend\n")
file.close
require file.path
20.times { eval("def zz#{_1} = [1, [2, 3]]") }
GC.start
[$top, $cls].each { |x| p x.backtrace_locations.first(1).map { |l| [l.lineno, File.basename(l.path) == File.basename(file.path)] } }
begin
  load file.path
  GC.start
  p $top.backtrace.size, $top.backtrace.first.include?(":2:in"), $cls.backtrace.first.include?(":7:in")
end

# ivars and tap of an exception
e = Plain.new("iv")
p try { e.instance_variable_set(:@x, 1); [e.instance_variable_get(:@x), e.instance_variable_defined?(:@y), e.tap { 1 }.equal?(e), e.then { 2 }] }

# a Mutex and a Monitor
[Mutex.new, Monitor.new].each do |m|
  p try { m.synchronize { 1 } }, (m.synchronize { break 2 })
  p caught { m.synchronize { raise Plain, "sync" } }.message, catch(:t) { m.synchronize { throw :t, 3 } }
  p lines(caught { m.synchronize { raise "l" } })
  p caught { m.synchronize }.class
end
def held(m) = [m.locked?, m.owned?, m.try_lock, m.locked?, m.owned?, m.unlock.equal?(m)]
m = Mutex.new
p try { held(m) }, (caught { m.unlock }.class), m.lock.equal?(m), caught { m.lock }.class, m.unlock.locked?
p caught { m.lock(1) }.message
mo = Monitor.new
p try { [mo.enter, mo.mon_locked?, mo.mon_owned?, mo.try_enter, mo.exit, mo.exit, mo.mon_locked?] }
class Thread::Mutex; alias old_sync synchronize; def synchronize = (old_sync { [:own, yield] }); end
p m.synchronize { 1 }, mo.synchronize { 1 }
def m.owned? = :single
p m.owned?, Mutex.new.owned?
class MyMutex < Mutex; def lock = (@n = @n.to_i + 1; super); attr_reader :n; end
mm = MyMutex.new
mm.lock
p mm.locked?, mm.n, mm.class

# a Thread
def slot(k, v) = (Thread.current[k] = v; [Thread.current[k], Thread.current.key?(k)])
p try { slot(:a, 1) }, slot("b", 2), Thread.current[:b], caught { slot(1, 2) }.class
class Thread; alias old_set []=; def []=(k, v); old_set(k, [v]); end; end
p slot(:a, 1)
