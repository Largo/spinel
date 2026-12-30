# A nil stored in an Integer Array from a value that --int-overflow=promote
# keeps boxed: a local, a parameter, a method's answer. The Array is read
# through its other name, and the read is nil, not 0.

def none(z) = z ? 4 : nil
def same(v) = v

def store_1(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.map! { |x| n }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_2(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c << n
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_3(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.fill(n)
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_4(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.push(n, 1)
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_5(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.map! { |x| case x when 1 then n else x end }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_6(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.map! { |x| next n if x == 1; x }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_7(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.map! { |x| y = x; y = n if x == 1; y }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_8(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.map! { |x| m, k = n, x; x == 1 ? m : k }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_9(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.push(*[z ? 1 : n])
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_10(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.map! { |x| x == 1 ? none(z) : x }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_11(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.map! { |x| x == 1 ? same(n) : x }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_12(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.map! { |x| x == 1 ? par : x }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_13(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.fill(par)
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_14(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    w = par; c.map! { w }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_15(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    w ||= n; c.map! { w }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_16(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.map! { |x| x + 1 }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

def store_17(z, par)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    k = 5; k += 1 while k < 40; c.map! { |x| x == 1 ? k : x }
  end
  i = 0
  while i < a.size
    v = a[i]
    print v.inspect, " "
    i += 1
  end
  puts
end

store_1(nil, nil)
store_1(1, 6)
store_2(nil, nil)
store_2(1, 6)
store_3(nil, nil)
store_3(1, 6)
store_4(nil, nil)
store_4(1, 6)
store_5(nil, nil)
store_5(1, 6)
store_6(nil, nil)
store_6(1, 6)
store_7(nil, nil)
store_7(1, 6)
store_8(nil, nil)
store_8(1, 6)
store_9(nil, nil)
store_9(1, 6)
store_10(nil, nil)
store_10(1, 6)
store_11(nil, nil)
store_11(1, 6)
store_12(nil, nil)
store_12(1, 6)
store_13(nil, nil)
store_13(1, 6)
store_14(nil, nil)
store_14(1, 6)
store_15(nil, nil)
store_15(1, 6)
store_16(nil, nil)
store_16(1, 6)
store_17(nil, nil)
store_17(1, 6)
