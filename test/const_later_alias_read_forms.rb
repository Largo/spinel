# `K = Other` in a file a method loads: from then on a path or a `defined?` that starts with K, a class to rescue and
# a const_get of K read the other class too, and a subclass made before keeps its superclass.
module M
  class K
    NAME = "slow"
    class Error < StandardError; end
    def go = "slow"
    def self.fail! = raise(Error, "slow error")
  end
  class Early < K; end
  class Other
    NAME = "other"
    EXTRA = 1
    class Error < StandardError; end
    def go = "other"
    def self.fail! = raise(Error, "other error")
  end
  def self.make = K.new
  def self.nm = K::NAME
  def self.extra = defined?(K::EXTRA) ? K::EXTRA : 0
  def self.by(name) = const_get(name).new.go
  def self.caught
    K.fail!
  rescue K::Error => e
    e.message
  end
  def self.is?(x) = x.is_a?(K) || K === x
end
def quick = require_relative("const_later_alias_read_forms_lib/late")
2.times do |i|
  quick if i == 1
  p M.make.go, M.nm, M::K::NAME, M.extra, defined?(M::K::EXTRA)
  p M.by(:K), M.by([:K, :Other].first), M.const_get("K")::NAME, Object.const_get("M::K").new.go
  p M.caught, M::Early.new.go, M::Early.superclass::NAME
  p M.is?(M::Other.new)
  p M::K.name, M.constants.sort
end
