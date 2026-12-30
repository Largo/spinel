# A break, a raise or a throw out of a walk over a generator ends its run: its
# ensure clauses run, and its Hash can take a new key again.
def gen(n)
  Enumerator.new do |y|
    y << 1
    y << 2
    y << 3
  ensure
    puts "ensure #{n}"
  end
end

%i[each map select reject flat_map filter_map find each_with_index with_index inject sum min_by group_by partition
   take_while find_index each_entry uniq to_h count any? sort_by cycle to_set minmax_by].each do |m|
  p gen(m).send(m) { break m }
end
p gen("each_slice").each_slice(2) { break 5 }
p gen("with_object").with_object([]) { |x, a| a << x; break a }
p gen("any?").any? { |x| x == 2 }
p gen("find").find { |x| x == 2 }
p gen("find_index").find_index { |x| x == 2 }
begin
  gen("raise").map { raise "x" }
rescue => e
  p e.message
end
p catch(:t) { gen("throw").map { throw :t, 4 } }
def ret = gen("return").map { return 5 }
p ret
def lam = [1, 2].map { |x| gen("inner").each { |y| break y + x } }
p lam
begin
  gen("next").each { |x| gen("nested #{x}").each { raise "y" if x == 2 } }
rescue => e
  p e.message
end

# an ensure clause that raises takes the place of the jump
bad = Enumerator.new do |y|
  y << 1
ensure
  raise "from ensure"
end
p((bad.each { break 3 } rescue $!.message))

h = { a: 1, b: 2 }
%i[group_by partition min_by each_with_index map select].each do |m|
  h.send(m).uniq { break }
  h[:"#{m}1"] = 1
  h.send(m).cycle { break }
  h[:"#{m}2"] = 1
  h.send(m).with_index { break }
  h[:"#{m}3"] = 1
  (h.send(m).map { raise "x" } rescue 0)
  h[:"#{m}4"] = 1
  catch(:z) { h.send(m).each_slice(2) { throw :z } }
  h[:"#{m}5"] = 1
end
p h.size

# the frames after it are in order
def deep(n) = n.zero? ? gen("deep").each { |x| break x } : deep(n - 1)
p Array.new(3) { deep(4) }

# a method that stops by itself, and a pattern in place of the block
gen("tw").take_while { false }
gen("pattern").any?(1)
gen("grep").grep(Integer) { break }
h = { a: 1, b: 2 }
h.group_by.find { true }
h[:f] = 1
h.group_by.any?(Array)
h[:g] = 1
h.group_by.grep(Array) { break }
h[:h] = 1
p h.size
