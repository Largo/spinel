# A mutation of an element assignment's value changes the element: the value
# of `h[k] = v` is v itself, the String the container now holds. It was a
# copy, and `(h[k] = +" y").lstrip!` left the Hash unchanged (kramdown's html
# converter: `(attr['class'] = ...).lstrip!`).
# spinel: share
h = {}
(h["k"] = +" y").lstrip!
p h
a = []
x = (a[0] = +"x ").rstrip!
p a, x
y = (a[1] = +"z").rstrip!
p a, y
class C
  def initialize = @attr = {}
  def go(v) = ((@attr["class"] = "#{v} ").rstrip!; @attr)
end
p C.new.go("q")
n = (h["n"] = +"abc").size
p n, h
k = :s
g = {}
(g[k] = +"Up").downcase!
p g
