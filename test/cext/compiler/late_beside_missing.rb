require_relative 'late_beside_missing'

p LateBesideMissing.asks(LateBesideMissing::Proxy.new, :first)
p LateBesideMissing.send_name([3], :first), LateBesideMissing.send_name([3, 4], :first, 1)
class LateBesideMissing::Proxy
  def respond_to_missing?(*) = true
end

module Kernel
  private

  def late_conv(object, options = nil) = "kernel #{object.inspect} #{options.inspect}"
end

def spread(object, name, *args) = object.__send__(name, *args)

def report
  proxy = LateBesideMissing::Proxy.new
  p LateBesideMissing.send_name(proxy, :late_conv, 1), LateBesideMissing.send_name(proxy, :late_conv, 1, 2)
  p LateBesideMissing.asks(proxy, :late_conv), LateBesideMissing.asks(1, :late_conv), LateBesideMissing.asks(1, :late_other)
  p LateBesideMissing.send_name(proxy, :late_other), LateBesideMissing.send_name(:x, :late_conv, 1)
  p proxy.__send__(:late_conv, 1), spread(proxy, :late_conv, *[1, 2]), proxy.late_other(1)
end

report
LateBesideMissing.take_over
report
