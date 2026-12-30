# Each way a nil can be stored in an Integer Array through a second name of it,
# read by the first in a loop that proves its index in range: the read is nil,
# not 0.

def store_map_bang(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.map! { |x| h[x] }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_map_bang_choice(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.map! { |x| x > 1 ? x : n }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_fill_block(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.fill { |i| h[i] }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_replace(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.replace([1, h[5]])
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_or_write(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c[6] ||= 9
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_or_write_own_size(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c[c.size + 1] ||= 9
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_and_write(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c[1] &&= n
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_push_splat(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.push(*[4, 5].map { |x| h[x] })
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_method_push(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.method(:push).call(h[5])
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_each_method_push(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    [h[5], 3].each(&c.method(:push))
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_method_index_write(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.method(:[]=).call(6, 9)
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_computed_index(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c[z.to_i + 6] = 9
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_instance_exec(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.instance_exec(6) { |k| self[k] = 9 }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_tap(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.tap { |x| x[6] = 9 }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_after_each(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.each { |x| x }[6] = 9
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_after_sort(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.sort![6] = 9
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_in_parens(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    (d = c)[6] = 9
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_chained_names(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    d = e = c
    d[6] = 9
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_or_name(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    d = z || c
    d[6] = 9
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_ternary(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    d = z ? [1] : c
    d[6] = 9
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_begin_ensure(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    d = (begin; c; ensure; 1; end)
    d[6] = 9
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_min_by(z)
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    d = [c, c].min_by { |x| x.size }
    d[6] = 9
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

store_map_bang(1)
store_map_bang(nil)
store_map_bang_choice(1)
store_map_bang_choice(nil)
store_fill_block(1)
store_fill_block(nil)
store_replace(1)
store_replace(nil)
store_or_write(1)
store_or_write(nil)
store_or_write_own_size(1)
store_or_write_own_size(nil)
store_and_write(1)
store_and_write(nil)
store_push_splat(1)
store_push_splat(nil)
store_method_push(1)
store_method_push(nil)
store_each_method_push(1)
store_each_method_push(nil)
store_method_index_write(1)
store_method_index_write(nil)
store_computed_index(1)
store_computed_index(nil)
store_instance_exec(1)
store_instance_exec(nil)
store_tap(1)
store_tap(nil)
store_after_each(1)
store_after_each(nil)
store_after_sort(1)
store_after_sort(nil)
store_in_parens(1)
store_in_parens(nil)
store_chained_names(1)
store_chained_names(nil)
store_or_name(1)
store_or_name(nil)
store_ternary(1)
store_ternary(nil)
store_begin_ensure(1)
store_begin_ensure(nil)
store_min_by(1)
store_min_by(nil)
