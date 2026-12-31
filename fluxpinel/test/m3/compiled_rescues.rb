# begin, rescue, else and ensure in compiled code: which clause runs, what a
# jump out of a clause does, and what $! says.

class Other < StandardError; end
class Picky
  def self.===(e) = e.message.size == 3
end

def plain(x)
  Integer(x)
rescue ArgumentError => e
  "bad #{e.message}"
ensure
  @last = x
end
def many(k)
  case k
  when 0 then raise(ArgumentError, "a")
  when 1 then raise(TypeError, "t")
  when 2 then raise(Other, "o")
  when 3 then raise("abc")
  when 4 then raise(IOError, "io")
  when 5 then :none
  end
rescue ArgumentError, TypeError => e
  [:one, e.message, $!.equal?(e)]
rescue *[Other, KeyError] => @kept
  [:two, @kept.message]
rescue Picky
  [:picky, $!.message]
rescue
  [:any, $!.class]
else
  [:else, $!]
ensure
  (@seen ||= []) << $!.class
end
def again(n)
  tries = 0
  begin
    tries += 1
    raise Other, "try #{tries}" if tries < n
    [:done, tries]
  rescue Other
    retry
  end
end
def out_of_ensure(x)
  [1, 2].each do |i|
    begin
      return i if x == 0
      raise "r" if x == 1
      next if x == 2
      break if x == 3
      throw :t, i if x == 4
    ensure
      (@out ||= []) << [x, i]
      return :ensure if x == 5
    end
  end
  :end
rescue => e
  e.message
end
def in_loop
  r = []
  i = 0
  while i < 6
    i += 1
    begin
      next if i == 1
      raise "x" if i == 2
      redo_it = i
      break if i == 5
      r << redo_it
    rescue
      r << :rescued
      next
    else
      r << :else
    ensure
      r << -i
    end
    r << :after
  end
  r
end
def nested(x)
  begin
    begin
      raise "inner"
    rescue => e
      raise Other, "outer" if x
      e.message
    ensure
      @n = $!&.message
    end
  rescue Other => e
    [e.message, e.cause&.message, @n]
  end
end
def values(x)
  a = begin
    Integer(x)
  rescue
    -1
  end
  b = (raise "q" if a < 0; a) rescue -2
  c = begin; 5; ensure; 6; end
  d = begin; a; rescue; 1; else; 7; end
  [a, b, c, d, $!]
end
def exits(x)
  begin
    x.zero? ? exit(3) : raise(NoMemoryError, "m")
  rescue StandardError
    :no
  end
rescue SystemExit => e
  e.status
rescue Exception => e
  e.class
end
def locals(x)
  y = 1
  begin
    y = 2
    raise if x
    y = 3
  rescue
    z = y
  end
  [y, z]
end
def reraises
  begin
    raise Other, "one"
  rescue => e
    begin
      raise e
    rescue => f
      return [f.equal?(e), f.backtrace.size == e.backtrace.size]
    end
  end
end
def bad_class
  raise "x"
rescue 5
  1
end
def blocks(a)
  a.map do |x|
    Integer(x)
  rescue ArgumentError
    next 0 if x == "n"
    x
  else
    :ok
  ensure
    @b = x
  end
end

90.times do |i|
  r = [plain("12"), plain("zz"), @last, (0..5).map { |k| many(k) }, @seen, again(1), again(4)]
  r << (0..5).map { |x| catch(:t) { out_of_ensure(x) } } << @out << in_loop << nested(true) << nested(false) << values("4") << values("k")
  r << exits(0) << exits(1) << locals(true) << locals(false) << reraises << (bad_class rescue [$!.class, $!.message]) << blocks(%w[1 a n]) << @b << $!
  p r if i % 30 == 0 || i == 89
  @seen = @out = nil
end

# a method that raises starts to raise something else, and an Exception gets another ===
def Integer(x) = raise(Other, "mine")
p((plain("1") rescue $!.message), values("4"))
def Other.===(e) = false
p((many(2)), (again(2) rescue [$!.class, $!.message]))
class << Other; remove_method :===; end
p many(2), again(2)

# rescue and a TracePoint, and binding in a clause
def seen_by(x)
  raise "tp" if x
  1
rescue => err
  v = 4
  [binding.local_variables, eval("err.message + v.to_s")]
end
90.times { seen_by(true) }
events = []
TracePoint.new(:raise) { |t| events << [t.event, t.lineno] }.enable { p seen_by(true) }
p events
