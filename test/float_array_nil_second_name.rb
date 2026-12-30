# A Float Array keeps its nils as an Integer Array does: a nil a write past the
# end leaves through a second name is nil for the first, not 0.0.

Pair = Struct.new(:x, :y)
def key(k:) = k

def float_by_alias(z)
  a = [3.5, 1.5, 2.5, 2.5]
  c = a
  c[c.size + 2] = 9.5 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def float_by_itself(z)
  a = [3.5, 1.5, 2.5, 2.5]
  c = a.itself
  c[c.size + 2] = 9.5 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def float_by_array_index(z)
  a = [3.5, 1.5, 2.5, 2.5]
  h = [a]
  c = h[0]
  c[c.size + 2] = 9.5 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def float_by_hash(z)
  a = [3.5, 1.5, 2.5, 2.5]
  h = { k: a }
  c = h[:k]
  c[c.size + 2] = 9.5 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def float_by_global(z)
  a = [3.5, 1.5, 2.5, 2.5]
  $kept = a
  c = $kept
  c[c.size + 2] = 9.5 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def float_by_lambda_argument(z)
  a = [3.5, 1.5, 2.5, 2.5]
  f = ->(x) { x }
  c = f.(a)
  c[c.size + 2] = 9.5 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def float_by_struct(z)
  a = [3.5, 1.5, 2.5, 2.5]
  c = Pair.new(a, 1).x
  c[c.size + 2] = 9.5 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def float_by_keyword(z)
  a = [3.5, 1.5, 2.5, 2.5]
  c = key(k: a)
  c[c.size + 2] = 9.5 if z
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

float_by_alias(nil)
float_by_alias(1)
float_by_itself(nil)
float_by_itself(1)
float_by_array_index(nil)
float_by_array_index(1)
float_by_hash(nil)
float_by_hash(1)
float_by_global(nil)
float_by_global(1)
float_by_lambda_argument(nil)
float_by_lambda_argument(1)
float_by_struct(nil)
float_by_struct(1)
float_by_keyword(nil)
float_by_keyword(1)
