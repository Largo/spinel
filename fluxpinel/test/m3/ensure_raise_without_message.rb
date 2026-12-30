# An exception that a raise gave no message goes on after an ensure clause that
# makes many objects: its text is still the one of the raise.
def busy
  yield
ensure
  200.times { |i| "a#{i}" * 50 }
end

[-> { raise ArgumentError }, -> { raise "" }, -> { raise ArgumentError, "" }, -> { raise }, -> { Integer("") },
 -> { raise Class.new(StandardError) }, -> { [].fetch(3) }].each do |b|
  busy { busy { b.call } }
rescue => e
  p e.class.name, e.message.sub(/0x\h+/, "")
end

begin
  busy { exit }
rescue SystemExit => e
  p e.message, e.status
end
p catch(:x) { busy { throw :x, 5 } }

g = Enumerator.new { |y| busy { y << 1; y << 2 } }
p g.first(1), g.first(2), g.next
f = Fiber.new { busy { Fiber.yield 1 } }
p f.resume
f.kill
p f.alive?
t = Thread.new { busy { sleep } }
Thread.pass until t.stop?
t.kill
p t.join.equal?(t), t.alive?

class Walk
  include Enumerable
  def each(&) = busy { [1, 2, 3].each(&) }
end
p Walk.new.to_enum.first(2), Walk.new.each_with_object({}).first(2), Walk.new.each_slice(2).first
