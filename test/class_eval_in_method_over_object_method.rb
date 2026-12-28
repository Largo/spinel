# A def that a method's class_eval makes in a class, over a method of Object
# (from a `class Object` body or the top level): Object's answers until the
# method has run. Beside a def for a builtin class whose methods are Object's
# guarded ones (Rational, Regexp), no other class answers respond_to? for it.
class Object
  def as_json(*) = "object"
end
def label = "top"
public :label
class Foo; end
class Bar < Foo; end

def later
  Foo.class_eval do
    def as_json(*) = "foo"
    def label = "foo label"
  end
  Range.class_eval do
    def as_json(*) = "range #{first}"
  end
end

def ask(v) = [v.as_json, v.label]
VALUES = [(1..3), Foo.new, Bar.new, 5, "s"]
foo = Foo.new
p foo.as_json, foo.label, (1..2).as_json
VALUES.each { |v| p ask(v) }
later
p foo.as_json, foo.label, (1..2).as_json
VALUES.each { |v| p ask(v) }

def builtins
  Range.class_eval do
    def tagged(*) = "range #{first}"
  end
  Integer.class_eval do
    def tagged(*) = "int"
  end
  Rational.class_eval do
    def tagged(*) = "rational"
  end
  Regexp.class_eval do
    def tagged(*) = "regexp"
  end
  Exception.class_eval do
    def tagged(*) = "exception"
  end
end
def tags(v) = [v.respond_to?(:tagged), v.respond_to?(:tagged, true), (v.tagged rescue $!.class)]
OTHERS = [(1..3), 5, 3r, RuntimeError.new("x"), /x/, :a, nil, Object.new, foo]
OTHERS.each { |v| p tags(v) }
builtins
OTHERS.each { |v| p tags(v) }
