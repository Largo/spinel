# A Symbol that reaches a block argument out of an Array or a Hash it was
# stored in under another name.
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end

t("local") { a = [1, "x"]; b = a; b << :upcase; ["a"].map(&a[2]) }
t("two locals") { a = [1, "x"]; b = a; c = b; c.push(:upcase); ["a"].map(&a[2]) }
def add_to(x) = x << :upcase
t("parameter") { a = [1, "x"]; add_to(a); ["a"].map(&a[2]) }

class Holder
  attr_accessor :list
  def ivar
    a = [1, "x"]
    @b = a
    @b << :upcase
    ["a"].map(&a[2])
  end
  def out_of_ivar
    @c = [1, "x"]
    d = @c
    d << :upcase
    ["a"].map(&@c[2])
  end
end
t("ivar") { Holder.new.ivar }
t("out of an ivar") { Holder.new.out_of_ivar }
t("attr_accessor") { h = Holder.new; h.list = [1, "x"]; b = h.list; b << :upcase; ["a"].map(&h.list[2]) }
Row = Struct.new(:list)
t("Struct member") { r = Row.new([1, "x"]); b = r.list; b << :upcase; ["a"].map(&r.list[2]) }
t("global") { $list = [1, "x"]; b = $list; b << :upcase; ["a"].map(&$list[2]) }
t("through a global") { a = [1, "x"]; $other = a; $other << :upcase; ["a"].map(&a[2]) }
LIST = [1, "x"]
t("constant") { b = LIST; b << :upcase; ["a"].map(&LIST[2]) }
t("block parameter") { a = [1, "x"]; a.tap { |q| q << :upcase }; ["a"].map(&a[2]) }
t("each") { a = [1, "x"]; [a].each { |z| z << :upcase }; ["a"].map(&a[2]) }
t("element of a Hash") { a = [1, "x"]; h = { k: a }; h[:k] << :upcase; ["a"].map(&a[2]) }
t("Hash") { a = { 1 => "x" }; b = a; b[2] = :upcase; ["a"].map(&a[2]) }
t("[]=") { a = [1, "x"]; b = a; b[2] = :upcase; ["a"].map(&a[2]) }
t("the answer of <<") { a = [1, "x"]; b = (a << 3); b << :upcase; ["a"].map(&a[3]) }
t("b = a = ") { b = a = [1, "x"]; b << :upcase; ["a"].map(&a[2]) }
t("multiple assignment") { a = [1, "x"]; b, c = a, 1; b << :upcase; ["a"].map(&a[2]) + [c] }
t("||=") { a = [1, "x"]; b = nil; b ||= a; b << :upcase; ["a"].map(&a[2]) }
t("a proc in there") { a = [1, "x"]; b = a; b << proc { |x| x * 2 }; b << :upcase; [["a"].map(&a[2]), ["a"].map(&a[3])] }
t("nil") { a = [1, "x"]; b = a; b << nil; b << :upcase; ["a", "b"].each(&a[2]).size }
t("neither") { a = [1, "x"]; b = a; b << :upcase; ["a"].map(&a[1]) }
