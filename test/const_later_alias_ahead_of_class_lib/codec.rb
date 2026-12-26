module Codec
  class Reader
    def initialize(text, opts) = (@text, @opts = text, opts)
    def read = "plain #{@text} #{@opts}"
  end
  class State
    def self.make = "plain state"
  end
  def self.read(text, opts = nil) = Reader.new(text, opts).read
  def self.state = State.make
end
