# A walk over a String-keyed Hash of thousands of entries reads each value
# through the slot its place in the order remembers. Deletes, stores, a
# growth, a walk inside a walk and lookups by the Hash's own keys in between
# all leave every walk with the entries and the order the Hash has.
def check(h, label)
  ks = h.keys
  sum = 0
  n = 0
  h.each { |k, v| sum += v.to_s.size + k.size; n += 1 }
  ok = true
  i = 0
  h.each_pair do |k, v|
    ok = false unless ks[i] == k && h[k] == v
    i += 1
  end
  by_keys = ks.all? { |k| h.key?(k) }
  puts "#{label}: #{h.size} #{n} #{sum} #{ok} #{by_keys} #{h.first.inspect} #{ks.last}"
end

si = {}
5000.times { |i| si["k#{i}"] = i }
check(si, "int values")
5000.times { |i| si.delete("k#{i}") if i % 3 == 0 }
check(si, "after deletes")
1000.times { |i| si["k#{i * 3}"] = -i }
check(si, "stored again")
si.delete("k1"); si.delete("k2997"); si["k1"] = 1
check(si, "head and tail")
20_000.times { |i| si["n#{i}"] = i }
check(si, "grown")
tot = 0
cnt = 0
si.each do |k, v|
  break if cnt == 50
  si.each { |k2, v2| tot += v2 if k2 == k }
  cnt += 1
end
p tot
si.delete_if { |k, _| k.start_with?("n") && k.size > 4 }
check(si, "delete_if")
p si.select { |k, v| v < 0 && v > -4 }, si.map { |k, v| v }.sum, si.values.sum
p si.min_by { |k, v| v }, si.count { |k, v| v.even? }, si.sum { |k, v| v }

ss = {}
6000.times { |i| ss["a#{i}"] = "v#{i % 7}" }
check(ss, "string values")
ss.each { |k, v| v << "!" if k.end_with?("00") }
3000.times { |i| ss.delete("a#{i * 2}") }
ss["a0"] = "back"
check(ss, "string values 2")
p ss.to_a.first(2), ss.to_a.last, ss.invert.size, ss.each_value.to_a.uniq.size

sp = {}
6000.times { |i| sp["p#{i}"] = i % 3 == 0 ? i : (i % 3 == 1 ? "s#{i}" : nil) }
check(sp, "mixed values")
sp.each { |k, v| sp[k] = 0 if v.nil? }
sp.reject! { |k, v| v == 0 }
check(sp, "mixed values 2")
p sp.count, sp.keys.first(3), sp.values.last(2), sp.find { |k, v| v == "s4" }
c = sp.dup
c["zz"] = 1
sp.delete("p0")
check(c, "copy")
check(sp, "original")
sp.clear
sp["only"] = 1
check(sp, "cleared")
