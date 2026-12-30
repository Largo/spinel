# (a required file that nothing holds)
first = [1, 2]
module PlainOnce
  LIST = []
  class A
    x = 1
    LIST << x << name
    def go(v = 5) = [v, __LINE__]
  end
  class << self
    y = 3
    LIST << y
    def on = [:on, __LINE__]
  end
  [1, 2].each { |q| r = q; LIST << r }
  LIST << [3].map(&->(z) { z + 1 }).first if LIST.empty?
end
PlainOnce::LIST.concat(first)
