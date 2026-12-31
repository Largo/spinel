# begin with rescue in compiled code: every way out of the statements, of a rescue and of else.
class Odd < StandardError; end
def fail_at(i, n) = i == n ? raise(Odd, "at #{i}") : i

def plain(i)
  begin
    fail_at(i, 3)
  rescue Odd => e
    "#{e.message}!"
  end
end
def with_else(i)
  begin
    x = fail_at(i, 3)
  rescue Odd
    :rescued
  else
    [:else, x]
  end
end
def return_in(i)
  begin
    return [:early, fail_at(i, 3)]
  rescue Odd
    return :from_rescue
  else
    return :never
  end
  :after
end
def loops(n)
  out = []
  i = 0
  while i < n
    i += 1
    begin
      next if i == 2
      break if i == 9
      out << fail_at(i, 4)
    rescue Odd => e
      out << e.message
      next if out.size > 100
      out << :r
    else
      out << :e if i == 6
      next
    end
    out << :tail
  end
  out
end
def tries
  n = 0
  begin
    n += 1
    raise Odd, "try #{n}" if n < 4
    [:done, n]
  rescue Odd
    retry
  end
end
def tries_else
  n = 0
  begin
    n += 1
    raise Odd if n < 3
  rescue Odd
    retry
  else
    [:else, n]
  end
end
def nested(i)
  begin
    begin
      fail_at(i, 1)
      raise ArgumentError, "arg" if i == 2
      Integer("x") if i == 3
      i
    rescue ArgumentError => e
      raise Odd, "from #{e.message[0, 8]}"
    end
  rescue Odd => e
    [e.message, e.cause&.class, $!.equal?(e)]
  end
end
def in_block(l)
  l.map do |i|
    begin
      next :skipped if i == 1
      fail_at(i, 2)
    rescue Odd
      break [:broke, i] if l.size > 4
      :r
    end
  end
end
def with_ensure(i, log)
  begin
    begin
      fail_at(i, 1)
    rescue Odd
      log << :r
      :v
    end
  ensure
    log << :e
  end
end
def modifier(i) = (fail_at(i, 1) rescue :mod)
def lists(i, *classes)
  begin
    raise [Odd, ArgumentError, TypeError, IOError][i], "x"
  rescue Odd, TypeError
    :first
  rescue *classes => e
    [:splat, e.class]
  rescue
    [:any, $!.class]
  end
end
def locals(i)
  a = 1
  b = "s"
  c = 2.5
  begin
    a = 2
    b = [i]
    fail_at(i, 1)
    c = 3.5
  rescue Odd
    a += 10
  end
  [a, b, c]
end
def deep(n) = n == 0 ? raise(Odd, "deep") : deep(n - 1)
def far(n)
  begin
    deep(n)
  rescue => e
    e.backtrace.size
  end
end
def empty_statements
  begin
  rescue Odd
    1
  else
    2
  end
end
def unmatched
  begin
    raise Odd, "through"
  rescue ArgumentError
    :wrong
  end
end
def captured(i)
  x = 0
  add = -> { x += i }
  begin
    add.()
    fail_at(i, 1)
    add.()
  rescue Odd
    add.()
    add.()
  end
  x
end

r = nil
40.times do
  log = []
  r = [(1..4).map { |i| plain(i) }, (2..3).map { |i| with_else(i) }, (2..3).map { |i| return_in(i) }, loops(20), tries, tries_else,
       (0..3).map { |i| nested(i) }, in_block([0, 1, 2]), in_block([0, 1, 3, 4, 2, 5]), with_ensure(0, log), with_ensure(1, log), log,
       modifier(0), modifier(1), (0..3).map { |i| lists(i, IOError) }, locals(0), locals(1), far(3), far(20), empty_statements,
       captured(1), captured(2), $!, (unmatched rescue $!.message)]
end
r.each { |x| p x }

# $! and the method that is running when a rescue is inside of a rescue
def around
  begin
    raise Odd, "outer"
  rescue Odd
    begin
      raise ArgumentError, "inner"
    rescue ArgumentError
      a = $!.message
    end
    [a, $!.message]
  end
end
40.times { r = around }
p r, $!

# throw, and an error in a block that is called from the statements
def thrown(x)
  begin
    throw :out, x
  rescue Odd
    :no
  end
end
40.times { |i| r = [catch(:out) { thrown(i) }, (begin [1, 2].each { |v| fail_at(v, 2) } rescue $!.message end)] }
p r

# the stack ends in the statements
def endless(n)
  begin
    endless(n + 1)
  rescue Odd
    :no
  end
end
2.times do
  endless(0)
rescue SystemStackError => e
  r = e.class
end
p r

# statements that eval, binding and define_method see
def seen(i)
  v = i
  begin
    v += 1
    eval("v += 10")
    raise Odd if i == 1
    binding.local_variable_get(:v)
  rescue Odd
    binding.local_variable_get(:v) + 100
  end
end
40.times { r = [seen(0), seen(1)] }
p r
