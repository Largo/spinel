# Calls of blocks that name their argument `it`, by the count of the arguments.

def err
  r = yield
  "no error: #{r.inspect}"
rescue ArgumentError => e
  e.message
end

def y0; yield; end
def y1(a); yield a; end
def y2(a, b); yield a, b; end

class D
  define_method(:one) { [it, self.class] }
end

pr = proc { it }
la = lambda { it }
20.times do |i|
  r = [y0 { it }, y1(1) { it }, y1([1, 2]) { it }, y2(3, 4) { it }, y1(5) { x = it; [1].each { |y| x += y }; [it, x] }, [[1, 2]].map { it },
       [7, 8].each_with_index.map { it }, { a: 1 }.map { it }, pr.call, pr.(1), pr.(1, 2), pr.([1, 2]), la.(1), y1(6, &la), err { la.call }, err { la.(1, 2) },
       D.new.one(1), err { D.new.one }, 3.instance_exec(4) { [self, it] }]
  r.each { |x| p x } if i == 19
end
