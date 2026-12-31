# An element read out of a container takes a splice of other kinds, whether
# the values are written as one literal, are scalars or come one by one.
def t; h = { k: [3, 1, 2], l: [4] }; h[:k][0, 1] = [nil, :q]; h; end
p t
def u; h = [%w[a b], ["c"]]; h[0][0, 1] = [nil, :q]; h; end
p u
def v; h = [%w[a b], ["c"]]; h[0][1..] = [1, 2]; h; end
p v
def a; h = { k: [3, 1, 2], l: [4] }; h[:k][0, 1] = :q; h; end
p a
def b; h = { k: [3, 1, 2], l: [4] }; h[:k][0, 1] = nil; h; end
p b
def c; h = { k: [3, 1, 2], l: [4] }; h[:k][0..1] = "s"; h; end
p c
def d; h = [[3, 1, 2], [4]]; h.first[0, 2] = ["s", :q]; h; end
p d
def e; h = [[3, 1, 2], [4]]; h.each { |r| r[0, 2] = ["s", :q] }; h; end
p e
