# A block whose body has a rescue, an else or an ensure, under each iterator:
# such a body is a node of its own kind, which has no bytecode (fx_jit_loop)
def tell(name)
  v = yield
  v = v.to_a if Enumerator === v
  puts "#{name}: #{v.inspect}"
rescue => e
  puts "#{name}: #{e.class} #{e.message}"
end

ONE = %i[each map flat_map select reject filter_map find find_index any? all? none? one? count sum
         sort_by min_by max_by minmax_by group_by partition uniq to_h each_entry each_with_index
         reverse_each take_while drop_while chunk_while slice_when zip delete_if keep_if collect!
         map! select! reject! each_index index rindex sort_by! uniq! tally_by cycle times upto step].freeze

def value(name, x)
  case name
  when :to_h then [x, x]
  when :cycle then ($turns += 1) < 5 ? x : throw(:out, :thrown)
  else x
  end
end

def run(name, recv)
  args = case name
         when :cycle then [2]
         when :upto then [9]
         when :step then [2]
         else []
         end
  $turns = 0
  r = recv.is_a?(Array) || recv.is_a?(Hash) ? recv.dup : recv
  return if !r.respond_to?(name) || (r == 5 && name == :sum)
  tell("#{name} rescue") { catch(:out) { r.send(name, *args) { |a| Integer(value(name, a)) rescue 0 } } }
  $turns = 0
  r = r.dup
  tell("#{name} do rescue") do
    catch(:out) do
      r.public_send(name, *args) do |a|
        value(name, a)
        raise ArgumentError, "three" if a == 3
        a
      rescue ArgumentError => e
        e.message.size
      end
    end
  end
end
[[3, 1, 2, 3], 1..4, 5].each { |recv| ONE.each { |name| run(name, recv) } }

# the same with the call written out, so that the compiled code sees the name
def direct(l, r, h)
  seen = []
  l.each_slice(2) do |a|
    seen << a.sum
  rescue TypeError
    seen << :no
  end
  l.each_cons(2) do |a, b|
    seen << a - b
  ensure
    seen << 0
  end
  seen << l.sort_by do |a|
    -a
  rescue NoMethodError
    0
  end
  seen << l.sum { |a| a * 2 }
  s = l.sum do |a|
    a > 2 ? raise("big") : a
  rescue
    100
  else
    7
  ensure
    seen << a
  end
  seen << s
  l.reverse_each do
    seen << :blind
  ensure
  end
  seen << (l.group_by do |a|
    a.odd?
  ensure
    a
  end)
  seen << (r.group_by do |a, b = 5, *c, k: 1|
    [a % 2, b, c, k]
  rescue
    nil
  end)
  r.each_slice(3) do |a, b, (c, d), e|
    seen << [a, b, c, d, e]
  rescue
    nil
  end
  h.each_with_object([]) do |(k, v), o|
    o << k << v
  ensure
    seen << o
  end
  seen << (l.min_by do
    _1
  rescue
    0
  end)
  seen << (l.max_by do
    -it
  rescue
    0
  end)
  seen << (l.partition do |a|
    next true if a == 1
    a == 2
  ensure
    seen << a if a == 2
  end)
  seen << (l.each_slice(1) do |a|
    break a if a == [2]
  rescue
    nil
  end)
  seen
end
a = direct([3, 1, 2], 1..5, { a: 1 })
p a
200.times { direct([3, 1, 2], 1..5, { a: 1 }) == a or abort "another answer" }

def turns(n)
  s = 0
  n.times do |i|
    s += i
    raise "x" if i % 7 == 0
  rescue
    s += 1
  end
  1.upto(n) do |i|
    s += i
  ensure
    s -= 1
  end
  (1..n).each do |i|
    next if i.odd?
    s += i
  ensure
    s += 2
  end
  Array.new(n) do |i|
    i
  rescue
    0
  end.each_slice(2) do |x, y|
    s += x * (y || 1)
  rescue TypeError
    s
  end
  s
end
p turns(3), turns(100), turns(1000)
