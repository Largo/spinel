# An Array made from an Integer Array with a nil in it has the nil too, however
# it was made: each read below gave 0 for it after a store through a second name.

def copy_splat(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = [*a]
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_splat(nil)
copy_splat(1)

def copy_replace(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = [1]
  b.replace(a)
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_replace(nil)
copy_replace(1)

def copy_shift(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = a.shift(6)
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_shift(nil)
copy_shift(1)

def copy_pop(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = a.pop(3)
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_pop(nil)
copy_pop(1)

def copy_rest(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  _x, *b = a
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_rest(nil)
copy_rest(1)

def copy_push_splat(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = [1, 2]
  b.push(*a)
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_push_splat(nil)
copy_push_splat(1)

def copy_insert_splat(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = [1, 2]
  b.insert(1, *a)
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_insert_splat(nil)
copy_insert_splat(1)

def copy_plus_write(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = [1, 2]
  b += a
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_plus_write(nil)
copy_plus_write(1)

def copy_array_new(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = Array.new(a)
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_array_new(nil)
copy_array_new(1)

def copy_flat_map(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = a.flat_map { |q| [q] }
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_flat_map(nil)
copy_flat_map(1)

def copy_dup(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = a.dup
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_dup(nil)
copy_dup(1)

def copy_slice(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = a[1..]
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_slice(nil)
copy_slice(1)

def copy_drop(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = a.drop(2)
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_drop(nil)
copy_drop(1)

def copy_reverse(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = a.reverse
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_reverse(nil)
copy_reverse(1)

def copy_slice_write(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = [1, 2]
  b[0, 1] = a
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_slice_write(nil)
copy_slice_write(1)

def copy_times(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = a * 2
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_times(nil)
copy_times(1)

def copy_concat(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = []
  b.concat(a)
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_concat(nil)
copy_concat(1)

def copy_values_at(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = a.values_at(0, 4)
  i = 0
  while i < b.size
    v = b[i]
    print v.inspect, " "
    i += 1
  end
  puts
end
copy_values_at(nil)
copy_values_at(1)
