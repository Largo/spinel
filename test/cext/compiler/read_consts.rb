require_relative "read_consts"

LIMIT = :top
module Mixed
  LIMIT = "mixed"
  KIND = [1, 2]
  class Inner; end
end
class Base
  LIMIT = 1.5
  HIDDEN = "hidden"
  private_constant :HIDDEN
  LIST = [1]
  KIND = :base
  TABLE = { 1 => 2 }
end
class Below < Base
  class Inner; end
  EPSILON = :own
  LIST = [3, 4]
end
class Mixes
  include Mixed
end
class Hooks
  def self.const_missing(name) = [self, name]
end
module Plain; end
Built = Struct.new(:a) do
  self::KIND = "built"
end

def try
  yield
rescue NameError => e
  [e.class, e.message, e.name, e.receiver]
end
all = [Base, Below, Mixes, Hooks, Mixed, Plain, Object, Float, Comparable, Math]
all.each do |k|
  p [k, try { ReadConsts.limit(k) }, try { ReadConsts.inner(k) }, try { ReadConsts.string(k) }]
  p [k, try { ReadConsts.hidden(k) }, try { ReadConsts.never(k) }, try { ReadConsts.epsilon(k) }, try { ReadConsts.hooked(k) }]
end
(all + [Built]).each { |k| p [k, try { ReadConsts.kind(k) }] }
p Base::LIST.sum, Below::LIST.first + 1, Base::TABLE.size
p ReadConsts.add(Base, 7), ReadConsts.add(Below, "x"), ReadConsts.add(Below, 8)
p Base::LIST, Below::LIST, Base::TABLE
p Class.new(Below).then { |k| [ReadConsts.limit(k), ReadConsts.inner(k)] }
