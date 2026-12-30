# An empty `[]` or `{}` as the argument of a method of an Array or Hash that
# holds several kinds: the literal has no element type, and include? looked for
# nil in its place.
def a
  v = [1] * 3
  v.insert(2, :k)
  v |= [nil, {}]
  v
end
def h
  v = { {} => 2, 3 => :x, nil => 4 }
  [v, 1][0]
end
p a.include?([]), a.member?([]), a.include?({}), a.index([]), a.index({}), a.rindex([]), a.count([]), a.count({})
p (a | [[]]).include?([]), (a | [[]]).index([]), (a - [nil]).include?(nil)
p a == [], a != [], a <=> [], a.eql?([])
b = a
p b.delete([]), b, b.delete({}), b
p h.key?([]), h.key?({}), h.include?([]), h.has_key?({}), h.value?([]), h.key([]), h[[]], h[{}]
p h.fetch([], :none), h.dig({}), h.values_at([], {})
p [a, h].map { |c| c.include?([]) }, [a, h].map { |c| c.include?({}) }
