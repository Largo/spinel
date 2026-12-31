# A default that reads a parameter an earlier default writes, or the parameter that has such a default.
def after_write(n, t = (n += 1), u = n * 2) = [n, t, u]
p after_write(1), after_write(1, 5), after_write(1, 5, 7)

def strings(s, t = (s = "b"), u = "#{s}#{t}") = [s, t, u]
p strings("ab"), strings("ab", "c")

# the body reads the local the first default writes, the second default the parameter
def own_name(n, t = (y = 10), u = t) = [n, y, t, u]
p own_name(1), own_name(1, 2), own_name(1, 2, 3)

# the body reads none of them
def only_last(n, t = (n += 1), u = n * 2) = [t, u]
p only_last(3), only_last(3, 0)

def keywords(n, t: (n += 1), u: [n, t]) = [n, t, u]
p keywords(1), keywords(1, t: 9), keywords(1, u: 0)

class Box
  attr_reader :all
  def initialize(size, half = (size -= size % 2) / 2, rest = [size, half]) = @all = [size, half, rest]
end
p Box.new(7).all, Box.new(7, 1).all
