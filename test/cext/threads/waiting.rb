require_relative 'cxl_sample'
# Ruby code C calls with the lock held (a conversion's to_int) waits, and the
# worker runs other threads meanwhile. What they raise, rescue and call must
# leave the waiting call's lock alone.
class SlowNumber
  def to_int
    sleep 0.2
    41
  end
end
rescued = Thread.new do
  begin
    sleep 0.1
    raise 'unrelated'
  rescue => error
    error.message
  end
end
inside = Thread.new { CxlSample.callback { |n| sleep 0.1; n + 1 } }
sleep 0.03
p CxlSample.number(SlowNumber.new)
p rescued.value, inside.value
p Array.new(4) { Thread.new { CxlSample.number(SlowNumber.new) } }.map(&:value)
