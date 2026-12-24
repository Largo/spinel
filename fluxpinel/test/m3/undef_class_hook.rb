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
