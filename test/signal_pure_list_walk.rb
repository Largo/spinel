# A loop that walks linked objects, or calls a short method that returns
# nothing, holds no poll at each pass: a SIGINT still ends it, a rescue sees
# the stores it made, and the objects it walked are whole afterwards.
class Node
  attr_reader :v
  attr_accessor :nxt

  def initialize(v, nxt)
    @v = v
    @nxt = nxt
  end
end

class Counter
  attr_reader :value

  def initialize
    @value = 0
    @step = 1
  end

  def increment
    @value = @value + @step
    nil
  end

  def own_sum(n)
    sum = 0
    i = 0
    while i < n
      sum += value
      i += 1
    end
    sum
  end
end

def build(n)
  head = nil
  n.times { |i| head = Node.new(i, head) }
  head
end

def walk(head)
  t = 0
  cur = head
  while cur
    t = (t + cur.v) & 0xffff
    cur = cur.nxt
  end
  t
end

def spin(counter)
  while true
    counter.increment
  end
end

def interrupt_soon
  pid = Process.pid
  spawn("sleep 0.2; kill -INT #{pid}")
end

list = build(100)
p walk(list)

# a ring: the walk ends only by the signal
last = list
last = last.nxt while last.nxt
last.nxt = list
child = interrupt_soon
begin
  walk(list)
  puts "not interrupted"
rescue Interrupt
  puts "left the ring"
end
Process.wait(child)
last.nxt = nil
GC.start
junk = Array.new(1000) { |i| Node.new(i, nil) }
p junk.size
p walk(list)

counter = Counter.new
child = interrupt_soon
begin
  spin(counter)
rescue Interrupt
  puts counter.value > 0 ? "counted" : "lost the count"
end
Process.wait(child)
c = Counter.new
3.times { c.increment }
p c.own_sum(1000)

# the method reads its local after the interrupt, so it is one the walk left
def walk_seen(head)
  cur = head
  seen = nil
  begin
    while cur
      cur = cur.nxt
    end
  rescue Interrupt
    seen = cur
  end
  seen
end
last.nxt = list
child = interrupt_soon
n = walk_seen(list)
Process.wait(child)
GC.start
puts n && n.v.between?(0, 99) ? "a node of the ring" : "no node"
