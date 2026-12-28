module Drops::Linux
  def self.listeners = Drops::Stats.new(0, 1).total
end
