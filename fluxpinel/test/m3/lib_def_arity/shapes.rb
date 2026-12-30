# defs that never run, or late: method_arity_kept.rb asks for their parameters
class Shapes
  def none
  end

  def req(a, b)
    [a, b]
  end

  def opt(a, b = [a, "#{a}"].map { |x| x }, c = 2)
    [a, b, c]
  end

  def rest(a, *r)
    [a, r]
  end

  def post(a, *r, (b, c), d)
    [a, b, c, d, r]
  end

  def keys(a, k: 1, **o)
    [a, k, o]
  end

  def need(a, k:, l: 2)
    [a, k, l]
  end

  def only_need(k:)
    k
  end

  def only_keys(k: 1)
    k
  end

  def no_keys(a, **nil)
    a
  end

  def anon(*, **, &)
    pass_on(*, **, &)
  end

  def all(...)
    pass_on(...)
  end

  def blk(a, &b)
    b.call(a)
  end

  def short(a, b = 1) = [a, b]

  def self.on_class(a, b = 1, *)
    [a, b]
  end

  def respond_to_missing?(name, all)
    name == :ghost && all
  end

  def pass_on(*a, **k, &b)
    [a, k, b&.call]
  end
end

class One
  def respond_to?(name)
    puts "asked for #{name}" if name == :to_hash
    super
  end

  def method_missing(name, *)
    name == :to_hash ? { a: 1 } : super
  end
end

class Two
  def respond_to?(name, all)
    puts "asked for #{name}, #{all}" if name == :to_hash
    super
  end
end

class Many
  eval "def many(#{(1..130).map { |i| "a#{i}" }.join(", ")})\n  a130\nend\n" \
       "def many_opt(#{(1..127).map { |i| "a#{i}" }.join(", ")}, b = 1)\n  b\nend\n" \
       "def edge(#{(1..127).map { |i| "a#{i}" }.join(", ")})\n  a127\nend\n" \
       "def edge_opt(#{(1..126).map { |i| "a#{i}" }.join(", ")}, *b)\n  b\nend\n"
end
