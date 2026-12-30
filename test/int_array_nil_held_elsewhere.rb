# An Integer Array held by a container, a global, a class variable, a
# constant, a closure, a Method, a Fiber or a thread is the same Array when it
# comes back: the nils a write past its end leaves are read as nil by its
# first name, not as 0.

class Holder
  ALL = [[0]]
  @@kept = [0]
  def self.keep(x) = (@@kept = x)
  def self.kept = @@kept
  def initialize(v) = (@v = v)
end
Pair = Struct.new(:x, :y)
def same(x) = x

def held_by_array_index(z)
  a = [3, 1, 2, 2]
  h = [a]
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

def held_by_hash(z)
  a = [3, 1, 2, 2]
  h = { k: a }
  c = h[:k]
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def held_by_hash_default(z)
  a = [3, 1, 2, 2]
  h = Hash.new(a)
  c = h[1]
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def held_by_array_first(z)
  a = [3, 1, 2, 2]
  h = [a, [0]]
  c = h.first
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def held_by_global(z)
  a = [3, 1, 2, 2]
  $kept = a
  c = $kept
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def held_by_class_variable(z)
  a = [3, 1, 2, 2]
  Holder.keep(a)
  c = Holder.kept
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def held_by_constant(z)
  a = [3, 1, 2, 2]
  Holder::ALL << a
  c = Holder::ALL.last
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def held_by_lambda_answer(z)
  a = [3, 1, 2, 2]
  f = -> { a }
  c = f.call
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def held_by_lambda_argument(z)
  a = [3, 1, 2, 2]
  f = ->(x) { x }
  c = f.(a)
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def held_by_method_object(z)
  a = [3, 1, 2, 2]
  c = method(:same).call(a)
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def held_by_fiber(z)
  a = [3, 1, 2, 2]
  c = Fiber.new { a }.resume
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def held_by_thread(z)
  a = [3, 1, 2, 2]
  c = Thread.new { a }.value
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def held_by_throw_value(z)
  a = [3, 1, 2, 2]
  c = catch(:x) { throw :x, a }
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def held_by_struct_index(z)
  a = [3, 1, 2, 2]
  c = Pair.new(a, 1)[0]
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def held_by_ivar_get(z)
  a = [3, 1, 2, 2]
  c = Holder.new(a).instance_variable_get(:@v)
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def pushed_by_boxed_method(z)
  a = [3, 1, 2, 2]
  h = [a, "x"]
  c = h[0]
  [z, 3].each(&c.method(:push))
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def pushed_by_boxed_method_proc(z)
  a = [3, 1, 2, 2]
  h = [a, "x"]
  c = h[0]
  m = c.method(:<<).to_proc
  m.call([4, nil, "s"][z.to_i])
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

held_by_array_index(nil)
held_by_array_index(1)
held_by_hash(nil)
held_by_hash(1)
held_by_hash_default(nil)
held_by_hash_default(1)
held_by_array_first(nil)
held_by_array_first(1)
held_by_global(nil)
held_by_global(1)
held_by_class_variable(nil)
held_by_class_variable(1)
held_by_constant(nil)
held_by_constant(1)
held_by_lambda_answer(nil)
held_by_lambda_answer(1)
held_by_lambda_argument(nil)
held_by_lambda_argument(1)
held_by_method_object(nil)
held_by_method_object(1)
held_by_fiber(nil)
held_by_fiber(1)
held_by_thread(nil)
held_by_thread(1)
held_by_throw_value(nil)
held_by_throw_value(1)
held_by_struct_index(nil)
held_by_struct_index(1)
held_by_ivar_get(nil)
held_by_ivar_get(1)
pushed_by_boxed_method(nil)
pushed_by_boxed_method(1)
pushed_by_boxed_method_proc(nil)
pushed_by_boxed_method_proc(1)
