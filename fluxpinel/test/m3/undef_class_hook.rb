# undef_method takes the hooks of Class away from the singleton class
class Base
  singleton_class.send(:undef_method, :inherited)
  define_singleton_method(:inherited) { |k| puts "sub #{k}" }
end
class Sub < Base; end
module Mod
  singleton_class.send(:undef_method, :included)
  begin
    singleton_class.send(:undef_method, :included)
  rescue NameError => e
    puts e.class
  end
  begin
    singleton_class.send(:undef_method, :inherited)
  rescue NameError => e
    puts e.class
  end
end
# and the other methods of Class, such as new
class Closed
  class << self
    undef_method :new
    def make = allocate
  end
end
p Closed.make.class, Closed.respond_to?(:new)
begin
  Closed.new
rescue NoMethodError => e
  puts e.message
end
begin
  Closed.singleton_class.undef_method(:new)
rescue NameError => e
  puts e.class
end
begin
  Closed.singleton_class.undef_method(:no_such)
rescue NameError => e
  puts e.class
end
