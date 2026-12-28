# a method_added hook sees `alias_method :m, :m`
class Hooked
  def self.method_added(name) = (@added ||= []) << name
  def m = 1
  alias_method :m, :m
  p @added
end
