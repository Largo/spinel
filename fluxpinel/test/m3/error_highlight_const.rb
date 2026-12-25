# ErrorHighlight is there before the program, and has no place for an
# error with no backtrace
p defined?(ErrorHighlight)
p ErrorHighlight::VERSION.is_a?(String)
p ErrorHighlight.spot(RuntimeError.new("x"))
p require("error_highlight")
class Thread::Backtrace::Location
  def spot(ex) = ErrorHighlight.spot(ex, backtrace_location: self)
end
begin
  raise "boom"
rescue => e
  p e.backtrace_locations.first.respond_to?(:spot)
end
