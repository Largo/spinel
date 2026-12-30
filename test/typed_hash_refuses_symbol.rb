# spinel: not-cruby
# (CRuby's Hashes hold the Symbol and true)
# A declared Hash of Integer values refuses a Symbol and a boolean, whose
# numbers in C it stored: `h["a"] = :q` put in 0.
#: (Hash[String, Integer]) -> Hash[String, Integer]
def hs(h)
  h["a"] = :q
  h
end
#: (Hash[Integer, Integer]) -> Hash[Integer, Integer]
def hk(h)
  h[:zz] = 1
  h
end
#: (Hash[Integer, Integer]) -> Hash[Integer, Integer]
def hm(h)
  h.store(1, true)
  h
end
#: (Array[Integer]) -> Array[Integer]
def ai(a)
  a.insert(0, :z)
  a.fill(:y, 0, 1)
  a.concat([:c])
  a
end
#: (Array[Integer]) -> Integer
def ix(a)
  a.index(:z) || -1
end
#: (Array[Integer]) -> bool
def inc(a)
  a.include?(:z)
end
#: (Integer) -> Integer
def pa(x)
  x
end
#: (Integer) -> Integer
def rt(x)
  :sym
end
#: (Array[Integer]) -> Integer
def ct(a)
  a.count(:z) + a.count(true)
end
#: (Hash[String, Float]) -> Hash[String, Float]
def hf(h)
  x = (h["a"] = :q)
  p x
  h
end
begin; p hf({ "b" => 1.5 }); rescue TypeError => e; puts e.message; end
begin; p hs({ "b" => 1 }); rescue TypeError => e; puts e.message; end
begin; p hk({ 1 => 1 }); rescue TypeError => e; puts e.message; end
begin; p hm({ 1 => 1 }); rescue TypeError => e; puts e.message; end
begin; p ai([1, 2]); rescue TypeError => e; puts e.message; end
begin; p ix([0, 1, 2]); rescue TypeError => e; puts e.message; end
begin; p inc([0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10]); rescue TypeError => e; puts e.message; end
begin; p ct([0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10]); rescue TypeError => e; puts e.message; end
