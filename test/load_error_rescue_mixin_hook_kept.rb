# A mixin whose hook may raise LoadError keeps the clause around it, in the
# file and in a file it requires.
module Raises
  def self.included(base) = raise(LoadError, "included in #{base}")
end
module Quiet
  def self.extended(base) = base.send(:include, self)
  def quiet = :quiet
end
class Holder
  begin
    include Raises
    p :not_reached
  rescue LoadError => e
    p e.message
  end
  begin
    extend Quiet
    p quiet
  rescue LoadError => e
    p e.message
  end
end
p Holder.new.quiet
begin
  require_relative "load_error_rescue_mixin_hook_kept/mixes"
  p :not_reached
rescue LoadError => e
  p e.message
end
