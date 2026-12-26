class Drops
  class Stats < Struct.new(:active, :queued)
    def total = active + queued
  end

  def initialize(active, queued) = @stats = Stats.new(active, queued)
  def total = @stats.total

  autoload :Linux, File.expand_path("linux", __dir__)
  autoload :Struct, File.expand_path("struct", __dir__)
  autoload :Watcher, File.expand_path("watcher", __dir__)
  autoload :Middleware, File.expand_path("middleware", __dir__)
end
