# Array#min and #max ask the least or greatest so far for its <=>, and those of
# a literal, a Hash, a Set, a Struct, an Enumerator and a program's Enumerable
# ask the new element: the order shows in what <=> prints and in which class an
# error names.
require 'set'

class K
  attr_reader :n
  def initialize(n)=@n=n
  def <=>(o) = (print "#{@n}<=>#{o.n} "; @n <=> o.n)
  def succ = K.new(@n + 1)
  def inspect = "K#{@n}"
end
A = [K.new(1), K.new(2), K.new(3)]
class En; include Enumerable; def each; A.each { |x| yield x }; end; end
S = Struct.new(:a, :b, :c)
def t(l) = (print l, ": "; r = yield; puts "=> #{r.inspect}")
[:min, :max].each do |m|
  t("array #{m}") { A.send(m) }
  t("each_entry #{m}") { A.each_entry.send(m) }
  t("each #{m}") { A.each.send(m) }
  t("enum #{m}") { En.new.send(m) }
  t("struct #{m}") { S.new(*A).send(m) }
  t("set #{m}") { Set.new(A).send(m) }
  t("lazy #{m}") { A.lazy.map { |x| x }.send(m) }
  t("to_a #{m}") { En.new.to_a.send(m) }
end
a = A
t("array min") { a.min }
t("each_entry min") { a.each_entry.min }
t("each max") { a.each.max }
t("enum min") { En.new.min }
t("enum max") { En.new.max }
t("struct min") { S.new(*a).min }
t("struct max") { S.new(*a).max }
t("set min") { Set.new(a).min }
t("lazy max") { a.lazy.map { |x| x }.max }
t("splat min") { [*a].min }
t("splat max") { [a[0], *a].max }
t("lit min") { [a[0], a[1]].min }
t("lit max") { [a[1], a[0], a[2]].max }
t("lit paren") { ([a[0], a[1]]).min }
t("lit send") { [a[0], a[1]].send(:min) }
t("lit safe") { [a[0], a[1]]&.min }
t("min 1") { a.min(1) }
t("max 2") { a.max(2) }
t("nested") { [[a[0], a[1]].min, a[2]].max }
t("map min") { [[a[0], a[1]], [a[1], a[2]]].map(&:min) }
t("block") { [a[0], a[1]].min { |x, y| x.n <=> y.n } }
