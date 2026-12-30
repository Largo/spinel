# sort, min and max ask the left element. String#<=> and Time#<=> turn to an
# object they do not know and call its <=> (rb_invcmp), Object's being 0 where
# the object is == to them, and Array#<=> reads an object that answers to_ary
# as that Array. A String beside a Hash or an Array of a subclass with a <=>,
# a String beside an object with only an ==, and a Time beside any object
# could not be ordered unless the object came first.
class Size
  attr_reader :n
  def initialize(n); @n = n; end
  def <=>(o); $log << "Size#{@n}"; o.is_a?(Time) ? 1 : @n <=> o.size; end
  def inspect; "#<Size #{@n}>"; end
end

class Bag < Hash
  def <=>(o); $log << "Bag"; o.is_a?(Time) ? -1 : size <=> o.size; end
end

class List < Array
  def <=>(o); $log << "List"; o.is_a?(Time) ? 1 : size <=> o.size; end
end

class Word < String
  def <=>(o); $log << "Word"; o.is_a?(Time) ? 1 : size <=> o.size; end
end

class Silent
  def <=>(o); $log << "Silent"; nil; end
  def inspect; "#<Silent>"; end
end

# equal to anything
class Any
  def ==(o); $log << "Any=="; true; end
  def inspect; "#<Any>"; end
end

class AnyBag < Hash
  def ==(o); $log << "AnyBag=="; true; end
end

# (Array#<=> asks no ==)
class AnyList < Array
  def ==(o); $log << "AnyList=="; true; end
end

class Plain
  def inspect; "#<Plain>"; end
end

class Listed
  def initialize(*items); @items = items; end
  def to_ary; $log << "to_ary"; @items; end
  def inspect; "#<Listed>"; end
end

class Texted
  def to_str; $log << "to_str"; "m"; end
  def inspect; "#<Texted>"; end
end

$log = []
def t(label)
  $log.clear
  r = yield
  puts "#{label}: #{r.inspect} #{$log.inspect}"
rescue ArgumentError => e
  puts "#{label}: #{e.message} #{$log.inspect}"
end

def ask(label, x, y)
  a = [x, y]
  t("#{label} sort") { a.sort }
  t("#{label} min") { a.min }
  t("#{label} max") { a.max }
  t("#{label} minmax") { a.minmax }
  t("#{label} min(1)") { a.min(1) }
  t("#{label} max(1)") { a.max(1) }
  t("#{label} each max") { a.each.max }
  b = [y, x]
  t("#{label} turned sort") { b.sort }
  t("#{label} turned min") { b.min }
  t("#{label} turned each min") { b.each.min }
end

time = Time.at(0).utc
ask("text size", "abc", Size.new(2))
ask("text bag", "abc", Bag.new)
ask("text list", "abc", List.new)
ask("text silent", "abc", Silent.new)
ask("time size", time, Size.new(2))
ask("time bag", time, Bag.new)
ask("time list", time, List.new)
ask("time word", time, Word.new("m"))
ask("time silent", time, Silent.new)
ask("time texted", time, Texted.new)
ask("array listed", [2, 1], Listed.new(2, 3))
ask("array listed text", ["b"], Listed.new("a", 1))
ask("array listed other", [1], Listed.new("a"))
ask("text any", "abc", Any.new)
ask("text any bag", "abc", AnyBag.new)
ask("text any list", "abc", AnyList.new)
ask("text plain", "abc", Plain.new)
ask("time any", time, Any.new)
ask("time any bag", time, AnyBag.new)
ask("time plain", time, Plain.new)

# the operators turn to the object too
any = Any.new
plain = Plain.new
t("text <=> any") { "abc" <=> any }
t("text < any") { "abc" < any }
t("text >= any") { "abc" >= any }
t("text <=> plain") { "abc" <=> plain }
t("text < plain") { "abc" < plain }
t("text clamp any") { "abc".clamp(any, any) }
t("text sort_by any") { [1, 2].sort_by { |i| i == 1 ? "abc" : any } }
