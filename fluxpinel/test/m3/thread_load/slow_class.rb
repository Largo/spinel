module Outer
  sleep 0.05
  class Slow
    A = 1
    sleep 0.05
    B = 2
  end
  class Second; end
end
