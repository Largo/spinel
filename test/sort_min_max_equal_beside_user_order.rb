# An object whose class has no <=> takes Object's: 0 for an operand that is
# ==, nil for any other. That holds beside a class of the program that has a
# <=> of its own (or includes Comparable): the comparison such a program
# installs found only the same object equal, so two equal Hashes, Ranges or
# Structs raised "comparison of Hash with Hash failed" as soon as one class
# anywhere defined <=>.

class Version
  include Comparable
  attr_reader :n
  def initialize(n); @n = n; end
  def <=>(o)
    $log << "#{@n}<=>"
    o.is_a?(Version) ? @n <=> o.n : nil
  end
  def inspect; "v#{@n}"; end
end

# includes Comparable and defines no <=>
class Bare
  include Comparable
  def inspect; "#<Bare>"; end
end

class Tag
  attr_reader :n
  def initialize(n); @n = n; end
  def ==(o)
    $log << "#{@n}==#{o.is_a?(Tag) ? o.n : o.inspect}"
    o.is_a?(Tag) && @n / 10 == o.n / 10
  end
  def inspect; "#<Tag #{@n}>"; end
end

# equal to anything
class Any
  def ==(o); $log << "Any==#{o.inspect}"; true; end
  def inspect; "#<Any>"; end
end

class Loud
  def ==(o); raise "asked"; end
end

class Plain
  def inspect; "#<Plain>"; end
end

class Bag
  include Enumerable
  def initialize(*items); @items = items; end
  def each; @items.each { |x| yield x }; self; end
end

Pair = Struct.new(:a, :b)
Point = Data.define(:x)

$log = []
def t(label)
  $log.clear
  r = yield
  puts "#{label}: #{r.inspect} #{$log.inspect}"
rescue ArgumentError, NoMethodError, RuntimeError => e
  puts "#{label}: #{e.class}: #{e.message} #{$log.inspect}"
end

t("versions") { [Version.new(2), Version.new(1)].sort }
t("version and tag") { [Version.new(2), Tag.new(1)].sort }
t("tag and version") { [Tag.new(1), Version.new(2)].sort }

t("tags sort") { [Tag.new(11), Tag.new(12)].sort }
t("tags sort!") { x = [Tag.new(11), Tag.new(12)]; x.sort!; x }
t("tags min(2)") { [Tag.new(11), Tag.new(12)].min(2) }
t("tags max(1)") { [Tag.new(11), Tag.new(12)].max(1) }
t("other tags sort") { [Tag.new(11), Tag.new(22)].sort }
t("other tags min") { [Tag.new(11), Tag.new(22)].min }
t("tag 11 sort") { [Tag.new(11), 11].sort }
t("loud") { [Loud.new, Loud.new].sort.size }
t("plains") { [Plain.new, Plain.new].sort }
t("plain twice") { x = Plain.new; [x, x].sort }
t("bare") { [Bare.new, Bare.new].max }
t("bare twice") { x = Bare.new; [x, x].max }

t("hashes") { [{a: 1}, {a: 1}].sort }
t("hashes max") { [{a: 1}, {a: 1}].max }
t("other hashes") { [{a: 1}, {a: 2}].sort }
t("ranges") { [(1..2), (1..2)].min }
t("string ranges") { [("a".."b"), ("a".."b")].max(2) }
t("other ranges") { [(1..2), (1...2)].min }
t("structs") { [Pair.new(1, 2), Pair.new(1, 2)].sort }
t("structs minmax") { [Pair.new(1, 2), Pair.new(1, 2)].minmax }
t("other structs") { [Pair.new(1, 2), Pair.new(1, 3)].sort }
t("structs of tags") { [Pair.new(Tag.new(11), 2), Pair.new(Tag.new(12), 2)].sort }
t("data") { [Point.new(x: 1), Point.new(x: 1)].max(2) }
t("regexps") { [/a/, /a/].sort }
t("exceptions") { [RuntimeError.new("a"), RuntimeError.new("a")].min }
t("methods") { [1.method(:+), 1.method(:+)].sort.size }
t("encodings") { [Encoding::UTF_8, Encoding::UTF_8].sort }
t("other encodings") { [Encoding::UTF_8, Encoding::BINARY].sort }
t("thread twice") { [Thread.current, Thread.current].sort.size }

# Array#min and #max ask the extreme so far of the next element, a literal's
# and Enumerable's the other way round: an == that is not symmetric tells.
nil_any = [nil, Any.new]
any_nil = [Any.new, nil]
true_any = [true, Any.new]
t("nil any min") { nil_any.min }
t("nil any max") { nil_any.max }
t("any nil min") { any_nil.min }
t("any nil max") { any_nil.max }
t("true any min") { true_any.min }
t("nil any each min") { nil_any.each.min }
t("any nil each max") { any_nil.each.max }
t("nil any bag min") { Bag.new(nil, Any.new).min }
t("any nil bag max") { Bag.new(Any.new, nil).max }
t("nil any lazy min") { nil_any.lazy.min }
t("any nil reverse_each max") { any_nil.reverse_each.max }
t("nil any pairs min") { nil_any.each_with_index.min }
t("any nil pairs max") { any_nil.each_with_index.max }
t("nil any slices min") { nil_any.each_slice(1).min }
t("nil any slice list min") { nil_any.each_slice(1).to_a.min }
nil_any_keys = {nil => 1, Any.new => 1}
any_nil_keys = {Any.new => 1, nil => 1}
t("nil any hash min") { nil_any_keys.min }
t("any nil hash max") { any_nil_keys.max }
t("any nil hash list max") { any_nil_keys.to_a.max }
t("nil any splat min") { [*nil_any].min }
t("nil any hash splat max") { [*nil_any_keys].max }
three = [Tag.new(11), Tag.new(12), Tag.new(13)]
t("three min") { three.min }
t("three max") { three.max }
mixed = [Version.new(2), Version.new(3), Version.new(1), nil]
mixed.pop
t("versions min") { mixed.min }
t("versions max") { mixed.max }

# held in an instance variable, a global and a captured local
class Shelf
  attr_accessor :items
  def initialize(items); @items = items; end
  def low; @items.min; end
  def top(n); @items.max(n); end
  def ordered; @items.sort; end
end

sh = Shelf.new([{a: 1}, {a: 1}])
t("ivar min") { sh.low }
t("ivar max(2)") { sh.top(2) }
t("attr sort") { sh.items.sort }
sh.items = [Tag.new(11), Tag.new(12)]
t("ivar tags sort") { sh.ordered }
t("ivar tags max(1)") { sh.top(1) }
$shelf = [(1..2), (1..2)]
t("global sort") { $shelf.sort }
held = [Pair.new(1, 2), Pair.new(1, 2)]
pick = -> { [held.min, held.max(1), held.sort.size] }
t("captured") { pick.call }
