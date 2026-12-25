# rubygems/core_ext/kernel_warn.rb: the program takes a function out of
# Kernel, defines its own, and calls the one it replaced.
module Kernel
  original = instance_method(:format)
  remove_method :format
  define_method(:format) { |*args| "<" + original.bind_call(self, *args) + ">" }
  private :format
end
puts format("%03d", 7)
puts format("%s-%s", "a", "b")

begin
  module Kernel; remove_method :no_such_function; end
rescue NameError => e
  puts e.class
end
begin
  Class.new { remove_method :format }
rescue NameError => e
  puts e.class
end
