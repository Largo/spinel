require_relative 'method_objects'

def got
  p yield
rescue StandardError => e
  p [e.class, e.message]
end

# methods named as a builtin's, which C hands a value of any kind
class Named
  def escape(s) = s
  def rfind(a) = [a]
  def open(a, b = 1) = [a, b]
  def first((a, b)) = [b, a]
  def call(a) = [:call, a]
  def square(x) = x * x
  def [](i) = i
  def []=(i, v)
    @set = [i, v]
  end
  def <<(x)
    (@all ||= []) << x
    self
  end
  def all = @all
  def set = @set
  def tell(*all, k: 1, &b) = [all, k, b ? b.call(k) : nil]
  attr_accessor :value
end
got { Regexp }
n = Named.new
got { CextMethods.y("x", &n.method(:escape)) }
got { CextMethods.y(3, &n.method(:rfind)) }
got { CextMethods.y(3, "z", &n.method(:open)) }
got { CextMethods.y([1, 2], &n.method(:first)) }
got { CextMethods.y("q", &n.method(:call)) }
got { CextMethods.y(1 << 20, &n.method(:square)) }
got { CextMethods.y(2.5, &n.method(:square)) }
got { CextMethods.y("s", &n.method(:square)) }
got { CextMethods.y(7, &n.method(:[])) }
got { CextMethods.y(7, "v", &n.method(:[]=)) }
got { n.set }
got { CextMethods.y(9, &n.method(:<<)).all }
got { CextMethods.call(n.method(:value=), 41) }
got { n.value }
got { CextMethods.call(n.method(:tell), 1, {k: 2}) }

# held in a Hash, an Array and an instance variable, and called from Ruby too
class Table
  def initialize = @by = {sum: method(:sum), "join" => method(:join)}
  def sum(a, b) = a + b
  def join(a, b = "-") = "#{a}#{b}"
  def [](name) = @by[name]
end
table = Table.new
got { CextMethods.y(1, 2, &table[:sum]) }
got { CextMethods.y(1.5, 2, &table[:sum]) }
got { CextMethods.y("a", "b", &table[:sum]) }
got { CextMethods.y(nil, &table["join"]) }
got { table[:sum].call(3, 4) }
got { table.sum(1 << 60, 1 << 60) }
got { [n.method(:rfind), table.method(:join)].map { |m| CextMethods.call(m, :s) } }

# never handed to C: the parameters keep their types
def total(list)
  t = 0
  list.each { |x| t += x }
  t
end
m = method(:total)
got { m.call([1, 2, 3]) }
got { m.arity }
got { [[1, 2], [3]].map(&method(:total)) }
got { total([4, 5]) }
