# A local bound from a conditional whose arm reads a String element of a
# container (`x = cells.empty? ? cells : cells.last`) holds the String the
# container holds, as one bound from the element read alone does: an append
# through it changes the container's element. The arm was boxed as a fresh
# copy, and the append was lost (kramdown's table parser).
# spinel: share
cells = [+"a"]
x = cells.empty? ? cells : cells.last
x << "b"
p cells
h = {k: +"v"}
t = h.empty? ? h : h[:k]
t << "w"
p h
n = [1, 2]
m = n.empty? ? n : n.last
p m
e = []
y = e.empty? ? e : e.last
y << +"z"
p e
