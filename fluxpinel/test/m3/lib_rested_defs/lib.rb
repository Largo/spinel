# frozen_string_literal: true

# (a required file: the body of each def is source text until its first call)
class Rested
  attr_accessor :log

  def plain(a, b = a * 2, *r, k: 1)
    s = 0
    i = 0
    while i < 40
      i += 1
      s += i if i.odd?
    end
    [1, 2, 3].each { |x| s += x * k }
    [a, b, r, k, s, "text\t#{a}", :"sym bol", 123_456_789_012_345_678_901, __LINE__, __method__]
  end

  def text
    "a frozen literal"
  end

  def regexp
    /a(\d+)#x/
  end

  def once(x)
    /#{x}-\d/o
  end

  def adder(n)
    count = 0
    ->(by) { count += by * n; [count, self.class, __LINE__] }
  end

  def scope(n)
    out = nil
    [n].each { |inner| own = inner + 1; out = binding }
    out
  end

  def own_scope(n)
    twice = n * 2
    binding
  end

  def names
    @made ||= define_singleton_method(:later) do |x = 5|
      [x, __method__]
    end
    [3, 4].map(&:to_s)
  end

  def defines
    def self.inner(v)
      [v, __method__, __LINE__]
    end
    Class.new do
      def go
        yield :gone
      end
    end
  end

  def walk
    return enum_for(:walk) unless block_given?
    i = 0
    while i < 6
      i += 1
      yield i
    end
    :walked
  end

  def waits(q, out)
    first = q.pop
    [1, 2].each { |x| first += x; out << q.pop }
    begin
      raise ArgumentError, "at #{first}"
    rescue => e
      out << e.message << e.backtrace_locations.first.lineno
    end
    first
  ensure
    out << :ensured
  end

  def deep(n, &blk)
    return blk.call if n.zero?
    r = deep(n - 1, &blk)
    r + [n]
  end

  def missing_name
    x = [1, 2].map { |v| v + 1 }
    x.no_such_name
  end

  def raises(v)
    [v].each do |x|
      text << "x" if x < 0
      raise ArgumentError,
            "of #{x}"
    end
  end

  def passes(...)
    plain(...)
  end

  def outer_call
    log << :before
    yield
    log << :after
    super_like { |v| log << v }
  end

  def super_like
    yield 1
    yield 2
  end
end

# (the parameters rest with the body)
class RestedParams
  def lazy(a, by = ->(x) { x * a }, *r, k: [a].each { |v| @seen = -> { v } }, **o, &b)
    [by, k, r, o]
  end

  def seen = @seen

  def flags(*args) = args.last

  ruby2_keywords def passes(*args)
    takes(*args)
  end

  def takes(*args, **opts)
    [args, opts]
  end

  def shape(a, (b, *c), d = 1, *e, f, g:, h: 2, **i, &j)
  end

  def empty(a, b: 1)
  end

  def nest(a = (def nested(z = 5) = z; 3))
    a
  end
end

class RestedChild < Rested
  def plain(a, b = 7, *r, k: 1)
    got = super
    got.first(5)
  end
end
