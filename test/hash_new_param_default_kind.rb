# A parameter whose default is a Hash.new with a block, or with a default of
# another kind than the body stores, holds that Hash.
def a1(x: Hash.new("d")); x["z"] = 9; x; end
p a1, a1["n"]
def a2(x: Hash.new { |h, k| h[k] = [] }); x["z"] = 9; x; end
p a2
def a3(x: Hash.new { |h, k| h[k] = [] }); x.default = 5; x; end
p a3, a3[:a]
def a4(x: Hash.new { |h, k| h[k] = [] }); x.default = nil; x; end
p a4, a4[:a]
def k(x = Hash.new { |h, k| h[k] = [] }); x["z"] = 9; x; end
p k
def l(x = Hash.new("d")); x["z"] = 9; x; end
p l
def m(x = Hash.new([])); x[1] = 9; x; end
p m
