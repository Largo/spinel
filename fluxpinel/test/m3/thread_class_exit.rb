# Thread.exit ends the calling thread (its ensure runs), and Thread.kill(t)
# ends t; Puma stops its server thread with Thread.exit
t = Thread.new do
  begin
    puts "in"
    Thread.exit
    puts "not here"
  ensure
    puts "ensure"
  end
end
p t.join.equal?(t), t.alive?, t.value
u = Thread.new { sleep }
sleep 0.05
p Thread.kill(u).equal?(u)
u.join
p u.alive?
[Fiber.new {}, 1, nil].each do |v|
  begin
    Thread.kill(v)
  rescue TypeError => e
    puts e.message
  end
end
at_exit { puts "at_exit" }
Thread.new { Thread.exit }.join
puts "main goes on"
Thread.exit
puts "not here either"
