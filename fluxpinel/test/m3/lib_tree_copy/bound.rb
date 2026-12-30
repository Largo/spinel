# (a required file with no Proc, where only a Binding holds the frames of its classes)
module Bound
  module Twice
    refine(Integer) { def twice = self * 2 }
  end

  class NoLocals
    WHERE = binding
  end

  class WithLocals
    using Twice
    a = 1
    b = [a, 2.twice]
    WHERE = binding
    2.times { |i| c = i + a; b << c }
  end
end
