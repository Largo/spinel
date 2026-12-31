# A thread that is ending already ignores another kill of itself, as CRuby
# does: the ensure that runs into it goes on to its end, in the thread's own
# code and in a Fiber the ensure resumes. So does a kill from another thread.
log = []

t = Thread.new do
  Thread.exit
ensure
  log << :first
  Thread.exit
  log << :rest
end
t.join
p log, t.status

log.clear
t = Thread.new do
  Thread.exit
ensure
  log << Fiber.new { Thread.exit; :fiber_goes_on }.resume
  log << :rest
end
t.join
p log

# each fiber on the way has its ensure cut by nothing
log.clear
t = Thread.new do
  Fiber.new do
    Thread.exit
  ensure
    Thread.current.kill
    log << :fiber
  end.resume
  log << :not_reached
ensure
  Thread.kill(Thread.current)
  log << :thread
end
t.join
p log

# a kill from another thread, then one of its own
log.clear
q = Queue.new
t = Thread.new do
  q << 1
  sleep
ensure
  Thread.exit
  log << :killed_from_outside
end
q.pop
t.kill
t.join
p log

# another thread kills it again while its ensure waits
log.clear
go_on = Queue.new
t = Thread.new do
  q << 1
  sleep
ensure
  q << 2
  go_on.pop
  log << :killed_twice_from_outside
end
q.pop
t.kill
q.pop
t.kill
go_on << 1
t.join
p log

# an ensure that leaves by break keeps the thread going, and it stays killed
log.clear
t = Thread.new do
  loop do
    Thread.exit
  ensure
    break
  end
  log << :after_break
  Thread.exit
  log << :still_going
end
t.join
p log
