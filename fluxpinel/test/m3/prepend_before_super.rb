# A module that another thread prepends while a call starts is not part of that call: its super goes on from the entry
# that the lookup found, and the method does not run twice.
module Twice
  def go(n) = [n, (super rescue nil)]
end

late = 0
klass = nil
done = false
stop = false
changer = Thread.new do
  until stop
    k = klass
    if k && !done
      k.prepend(Twice)
      done = true
    end
    Thread.pass
  end
end
20.times do
  k = Class.new { include Twice }
  o = k.new
  done = false
  klass = k
  n = 0
  until done || n > 2_000_000
    before = done
    r = o.go(n)
    late += 1 if r[1] && !before
    n += 1
  end
  klass = nil
end
stop = true
changer.join
p late
