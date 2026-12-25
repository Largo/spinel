# `x.timeout = v` on a boxed receiver reaches an attr_accessor's writer too,
# beside a class with its own `timeout=` and beside an IO.
class Custom
  attr_reader :timeout

  def timeout=(value)
    @timeout = [:custom, value]
  end
end

class Plain
  attr_accessor :timeout, :winsize
end

class Limits
  attr_writer :timeout

  def seen = @timeout
end

def set(target, value)
  target.timeout = value
end

plain = Plain.new
custom = Custom.new
limits = Limits.new
[plain, custom, limits].each_with_index { |o, i| p set(o, i + 1) }
p plain.timeout, custom.timeout, limits.seen
p set(plain, "soon"), plain.timeout
p set(plain, nil), plain.timeout
p set($stdin, 2.5), $stdin.timeout
$stdin.timeout = nil

def size(target, value) = (target.winsize = value)
p size(plain, [24, 80]), plain.winsize

begin
  set(3, 1)
rescue NoMethodError => e
  puts e.message
end
