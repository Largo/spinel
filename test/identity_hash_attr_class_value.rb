# An identity Hash in an instance variable, reached through a value that may
# also be the File class: the test for the class ahead of File.delete, and
# the store whose value is answered, are no other use of the Hash.
class IMap
  def initialize
    @map = {}.compare_by_identity
    nil
  end
  def [](key) = @map[key]
  def []=(key, value)
    @map[key] = value
  end
  def delete(key) = @map.delete(key)
  def key?(key) = @map.key?(key)
  def size = @map.size
end
k = [File, IMap.new, 5][ARGV.size + 1]
a = "a".dup
k[a] = 1
k["a".dup] = 2
k[:s] = File
p k.size, k[a], k["a"], k.key?(a)
p k.delete("a".dup), k.delete(a), k.size, k[:s]
m = IMap.new
v = (m[a] = 3)
p v, m[a], m["a".dup]
def drop(h, k) = h.delete(k)
p drop({"a" => 1}, "a"), drop(m, a)
