module Loaded
  class << self
    def x = 1
    alias_method :y, :x
    alias z x
  end
  def self.setup
    require_relative "by_name"
  end
end
class Made
  def v = :old
  alias w v
  def load = require_relative("made")
end
