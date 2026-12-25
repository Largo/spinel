# Thread.exit ends the thread that calls it, Thread.kill(t) the thread it is given
t = Thread.new { begin; Thread.exit; puts "not reached"; ensure; puts "ensure runs"; end }
t.join
p t.alive?, t.value, t.status

t = Thread.new { sleep 5 }
sleep 0.05
p Thread.kill(t).equal?(t)
t.join
p t.alive?, t.status

begin
  Thread.kill(1)
rescue TypeError => e
  puts e.class
end
p Thread.respond_to?(:exit), Thread.respond_to?(:kill)

q = Queue.new
t = Thread.new { q << 1; Thread.exit; q << 2 }
t.join
p q.size
