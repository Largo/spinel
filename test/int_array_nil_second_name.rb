# An Integer Array has one set of elements whatever name it is written
# through. Past the end `c[c.size + 2] = 9` leaves nils, and a read of the
# Array by its first name saw 0 there when the second name came from
# `a.itself`, a multiple assignment, a writer, a Struct or a keyword.

class Holder
  attr_accessor :v
  def initialize(v) = (@v = v)
end
Pair = Struct.new(:x, :y)
Point = Data.define(:x)
class Parent; def go(x) = x; end
class Child < Parent; def go(x) = super; end
class Any
  def method_missing(_name, *k) = k[0]
  def respond_to_missing?(*) = true
end
def same(x) = x
def pair(x) = [x, 1]
def put_key(k:) = (k[k.size + 2] = 9)
def put_opt(_n, k = [1]) = (k[k.size + 2] = 9)
def put_rest(*k) = (k[0][k[0].size + 2] = 9)
def lend(x) = yield(x)

def by_itself(z)
  a = [3, 1, 2, 2]
  c = a.itself
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_array_call(z)
  a = [3, 1, 2, 2]
  c = Array(a)
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_multiple_assignment(z)
  a = [3, 1, 2, 2]
  c, _d = a, 1
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_literal_unpacked(z)
  a = [3, 1, 2, 2]
  c, _d = [a, 1]
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_reader(z)
  a = [3, 1, 2, 2]
  c = Holder.new(a).v
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_writer(z)
  a = [3, 1, 2, 2]
  h = Holder.new([0])
  h.v = a
  c = h.v
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_struct(z)
  a = [3, 1, 2, 2]
  c = Pair.new(a, 1).x
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_data(z)
  a = [3, 1, 2, 2]
  c = Point.new(x: a).x
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_ivar_set(z)
  a = [3, 1, 2, 2]
  h = Holder.new([0])
  h.instance_variable_set(:@v, a)
  c = h.v
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_super(z)
  a = [3, 1, 2, 2]
  c = Child.new.go(a)
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_pair_answer(z)
  a = [3, 1, 2, 2]
  c, _n = pair(a)
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_method_missing(z)
  a = [3, 1, 2, 2]
  c = Any.new.foo(a)
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_chained_write(z)
  a = [3, 1, 2, 2]
  $g = c = same(a)
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_answer_in_literal(z)
  a = [3, 1, 2, 2]
  h = [c = same(a)]
  c = h[0]
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_keyword(z)
  a = [3, 1, 2, 2]
  put_key(k: a) if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_optional(z)
  a = [3, 1, 2, 2]
  put_opt(1, a) if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_rest(z)
  a = [3, 1, 2, 2]
  put_rest(a) if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_yield(z)
  a = [3, 1, 2, 2]
  lend(a) { |x| x[x.size + 2] = 9 if z }
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def by_send(z)
  a = [3, 1, 2, 2]
  a.itself.send(:[]=, 6, 9) if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

by_itself(nil)
by_itself(1)
by_array_call(nil)
by_array_call(1)
by_multiple_assignment(nil)
by_multiple_assignment(1)
by_literal_unpacked(nil)
by_literal_unpacked(1)
by_reader(nil)
by_reader(1)
by_writer(nil)
by_writer(1)
by_struct(nil)
by_struct(1)
by_data(nil)
by_data(1)
by_ivar_set(nil)
by_ivar_set(1)
by_super(nil)
by_super(1)
by_pair_answer(nil)
by_pair_answer(1)
by_method_missing(nil)
by_method_missing(1)
by_chained_write(nil)
by_chained_write(1)
by_answer_in_literal(nil)
by_answer_in_literal(1)
by_keyword(nil)
by_keyword(1)
by_optional(nil)
by_optional(1)
by_rest(nil)
by_rest(1)
by_yield(nil)
by_yield(1)
by_send(nil)
by_send(1)
