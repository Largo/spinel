# The frames in a backtrace of [] and []=. CRuby runs them in place, with no frame, on a plain Hash, and on a plain Array
# when the index is an Integer or the call reads.
class Ix
  def to_int = raise("x")
  def hash = raise("x")
end
class MyArray < Array; end
class MyHash < Hash; end
S = Struct.new(:a)

def t
  yield
rescue => e
  puts "#{e.class} " + e.backtrace[0, 3].map { |l| l[/'.*'/] }.join(" < ")
end
def set(x, i) = (x[i] = 1)
def get(x, i) = x[i]
def multi(x, i)
  x[i], b = 1, 2
  b
end
def res(x, i)
  raise "q"
rescue => x[i]
  x
end
def orw(x, i) = x[i] ||= 1
def opw(x, i) = x[i] += 1

2.times do
  t { set([1].freeze, 0) }
  t { set([1], Ix.new) }
  t { set({}, Ix.new) }
  t { set({}.freeze, 1) }
  t { set(MyHash.new, Ix.new) }
  t { set(MyHash.new.freeze, 1) }
  t { set(MyArray.new, Ix.new) }
  t { set(S.new(1), :z) }
  t { get([1], Ix.new) }
  t { get({ 1 => 2 }, Ix.new) }
  t { get(MyHash[1, 2], Ix.new) }
  t { get(MyArray[1], Ix.new) }
  t { get(S.new(1), 5) }
  t { get("abc", Ix.new) }
  t { multi([1].freeze, 0) }
  t { multi([1], Ix.new) }
  t { multi({}, Ix.new) }
  t { multi(S.new(1), :z) }
  t { res({}, Ix.new) }
  t { orw([1], Ix.new) }
  t { opw([1], Ix.new) }
  t { orw(S.new(1), 5) }
  t { opw(S.new(1), :z) }
  h = MyHash[1, 2]
  t { h.each { set(h, 3) } }
  40.times do
    multi([1], 0)
    res({}, 1)
    orw([1], 0)
    opw([1], 0)
    set({}, 1)
    set([1], 0)
    set(MyHash.new, 1)
    get([1], 0)
    get({ 1 => 2 }, 1)
    get(MyHash.new, 1)
  end
end
