# Two names of one method, a flag that a method gets later, and the line of a frame that called nothing yet.

# super to a method that a module has under two names
module Api
  def get = send(:"#{__callee__}_impl")
  alias put get
  def get_impl = "get"
  def put_impl = "put"
end
class Client
  include Api
  def get = super
  def put = super
end
100.times { Client.new.get }
p 100.times.map { Client.new.put }.tally, Client.new.get

class Base
  def a = [__callee__, __method__]
  alias b a
  define_method(:c, instance_method(:a))
end
class Sub < Base
  def a = super
  def b = super
end
o = Sub.new
100.times { o.a }
100.times { o.b }
p o.a, o.b

# ruby2_keywords on a method that is compiled already
def take(*a, **k) = [a, k]
def hand(*a)
  x = 1
  y = x + 2
  take(*a)
end
def call_hand = hand(1, k: 2)
100.times { call_hand }
p call_hand
self.class.send(:ruby2_keywords, :hand)
p call_hand
100.times { call_hand }
p call_hand

# the line of a when, and of a loop that another thread raises into
class Bad
  def ===(o) = raise("no")
end
BAD = Bad.new
def pick(a)
  b = BAD
  a.size
  case a
  when Integer, String then 0

  when b then 1
  end
end
100.times { pick([1]) rescue 0 }
begin
  pick([1])
rescue => e
  puts e.backtrace[1][/:(\d+):/, 1].to_i - method(:pick).source_location[1]
end

def one = 1
def spin(n)
  x = one

  while x < n
    x += 1
  end
end
50.times { spin(5) }
t = Thread.new { spin(10**15) }
t.report_on_exception = false
sleep 0.001 until t.backtrace&.first&.include?("spin")
sleep 0.02
t.raise("stop")
begin
  t.join
rescue => e
  l = e.backtrace[0][/:(\d+):/, 1].to_i - method(:spin).source_location[1]
  p l == 3 || l == 4
end

# a TracePoint that a call of the compiled method switches on
def switch(x) = ($tp.enable if x)
def traced(x)
  a = "a"
  switch(x)
  a + "b"
  a == "b"
  a[0]
  a.upcase
  $tp.disable if x
end
log = []
$tp = TracePoint.new(:c_call) { |t| log << t.method_id unless t.method_id == :disable }
100.times { traced(false) }
traced(true)
p log
