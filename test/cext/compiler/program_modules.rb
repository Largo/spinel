module CextOuter
  module Inner
    class Klass; end
  end
end
module CextPathed; end
module CextPathed::Deep; end
class Deep; end
require_relative "program_modules"

class Taker
  include CextOuter::Inner
end
class Other
  include CextPathed::Deep
end
p CextOuter.own, CextOuter::Inner.own, CextOuter::Inner::Klass.own
p Taker.new.of_instance, CextOuter::Inner::Klass.new.of_instance, Other.new.of_instance
p CextOuter.class, CextOuter::Inner.class, CextOuter::Inner::Klass.class, CextPathed::Deep.class
begin
  Deep.new.of_instance
rescue NoMethodError => e
  puts e.message
end
