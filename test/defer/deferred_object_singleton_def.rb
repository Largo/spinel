# Compiled with --defer-refusals: def self.m, and class << self with a def, in an instance method give one object a
# method of its own. The statement raises NotImplementedError where it runs, and the calls of the name in the class
# compile as they stand (eventmachine's Socks4 handler). Without the flag such a call is refused.
# spinel: defer-refusals: 3:[[:own, "a"], [:own, "run"]] "class again"
# spinel: defer-message: singleton method on self inside an instance method
class Session
  def initialize = @seen = []
  def receive(data) = @seen << [:own, data]
  def handshake
    class << self
      def receive(data) = @seen << [:handshake, data]
      def post_init = receive("init")
    end
  end
  def restore
    class << self
      remove_method :receive
    end
  end
  def one_line
    def self.receive(data) = @seen << [:handshake, data]
  end
  def run = receive("run")
  attr_reader :seen
end
class Plain
  def self.receive(data) = "class #{data}"
  def self.again = receive("again")
end
s = Session.new
s.receive("a")
s.run
p s.seen
p Plain.again
s.handshake
s.restore
s.one_line
