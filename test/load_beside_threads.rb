# Code that runs beside the load's statements: a thread's calls to methods a later statement makes
Q = Queue.new
OUT = Queue.new
class Worker
  def run(x) = finish(x)
end
t = Thread.new do
  while (x = Q.pop) != :stop
    begin
      OUT << Worker.new.run(x)
    rescue NoMethodError => e
      OUT << "no #{e.name}"
    end
  end
end
Q << 1
puts OUT.pop
class Worker
  def finish(x) = "done #{x}"
end
Q << 2
puts OUT.pop
class Worker
  def finish(x) = "again #{x}"
end
Q << 3
puts OUT.pop
Q << :stop
t.join

def on_exit_say = "nothing"
at_exit { puts on_exit_say, tail_method }
def on_exit_say = "bye"
def tail_method = "tail"
