# `K.module_eval do alias b a end` in the body of another module reopens K, also through a local that the body sets by
# a condition the program's text decides (cgi/escape.rb), and through one that names the body's own module.
module Fast
  def one = 1
  def two = 2
end
module Space
  class Item
    def name = "item"
  end
end

module Plain
  def one = 10
  Fast.module_eval do
    alias uno one
    alias_method :dos, :two
  end
  Space::Item.class_eval do
    alias title name
  end
  target = defined?(Fast) && Fast.method_defined?(:one) ? Fast : self
  target.module_eval do
    alias eins one
  end
  other = defined?(Fast) && Fast.method_defined?(:three) ? Fast : self
  other.module_eval do
    alias ten one
  end
end

class User
  include Fast
end
class PlainUser
  include Plain
end
u, q = User.new, PlainUser.new
p u.uno, u.dos, u.eins, Space::Item.new.title
p q.ten, u.respond_to?(:ten), q.respond_to?(:eins), q.respond_to?(:uno)
p Fast.instance_methods(false).sort, Plain.instance_methods(false).sort
