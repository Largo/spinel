# A require or an autoload of a file that another thread runs waits until the
# file ends, so no thread sees a constant missing or half of a class.
$:.unshift File.join(__dir__, "thread_load")
module Outer
  autoload :Slow, "slow_class"
  autoload :Second, "slow_class"
end
Object.autoload :FailsOnce, "fails_once"

p 6.times.map { |i| Thread.new { sleep i * 0.015; Outer::Slow::B } }.map(&:value)
p Outer.autoload?(:Second)
p 4.times.map { |i| Thread.new { sleep i * 0.01; [require("slow_file"), SLOW_FILE] } }.map(&:value).map(&:to_s).sort
p $loads

# another constant of the file, and a require of an autoload's file
module Other
  autoload :One, File.join(__dir__, "thread_load", "other.rb")
  autoload :Two, File.join(__dir__, "thread_load", "other.rb")
end
one = Thread.new { Other::One.name }
two = Thread.new { sleep 0.02; Other::Two.name }
three = Thread.new { sleep 0.02; [require_relative("thread_load/other"), Other::Two::X] }
p one.value, two.value, three.value

# the file raises in the first thread: the one that waited runs it again
first = Thread.new { FailsOnce rescue $!.message }
second = Thread.new { sleep 0.01; FailsOnce rescue $!.message }
p first.value, second.value, $tries

# two threads whose files share a file
p [Thread.new { require "cross_a" }, Thread.new { sleep 0.03; require "cross_c" }].map(&:value)

# a thread that waits can be killed, and one that raises lets go
loader = Thread.new { require "forever" }
Thread.pass until $started
waiter = Thread.new { require "forever" }
sleep 0.02
waiter.kill
p waiter.join(1) == waiter
raised = Thread.new { require "forever" rescue $!.message }
sleep 0.02
raised.raise "stop"
p raised.value
loader.kill
loader.join
p defined?(CROSS_A), $LOADED_FEATURES.any? { |f| f.end_with?("forever.rb") }
