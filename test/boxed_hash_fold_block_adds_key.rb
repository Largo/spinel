# A Hash held as one of several kinds takes no new key while a fold, a sort_by
# or an indexed walk of it runs its block, and an entry the block deleted is
# not met.
def report(name)
  h = [{a: 1, b: 2}, 5][0]
  r = yield h
  puts "#{name}: #{r.inspect} #{h}"
rescue => e
  puts "#{name}: #{e.class} #{e.message} #{h}"
end

h = [{a: 1, b: 2}, 5][0]
begin; h.reduce(0) { |x, y| h[:n] = 1; 0 }; rescue => e; p e; end
begin; h.reduce { |x, y| h[:n] = 1; x }; rescue => e; p e; end
begin; h.inject([]) { |x, (k, v)| h[:n] = 1; x }; rescue => e; p e; end
begin; h.sort_by { |x, y| h[:n] = 1; 0 }; rescue => e; p e; end
begin; h.each_slice(1) { |x| h[:n] = 1 }; rescue => e; p e; end
begin; h.each_cons(2) { |x| h[:n] = 1 }; rescue => e; p e; end
begin; h.each_with_index.map { |x, y| h[:n] = 1; 0 }; rescue => e; p e; end
begin; h.each_with_index.select { |x, y| h[:n] = 1 }; rescue => e; p e; end
begin; h.sum { |x, y| h[:n] = 1; 1 }; rescue => e; p e; end
begin; h.find_all { |x, y| h[:n] = 1 }; rescue => e; p e; end
begin; h.uniq { |x| h[:n] = 1 }; rescue => e; p e; end
begin; h.min { |x, y| h[:n] = 1; 0 }; rescue => e; p e; end
p h

h[:c] = 3
h.each_slice(2) { |s| h.delete(:c); p s }
h[:c] = 3
h[:d] = 4
h.each_cons(2) { |s| h.delete(:c); p s }
p h

report(:select) { |h| h.select { |k, v| h[:n] = 1; v == 1 } }
report(:reject) { |h| h.reject { |k, v| h[:n] = 1; v == 1 } }
report(:store_old) { |h| h.reduce(0) { |s, (k, v)| h[:b] = 7; s + v } }
report(:break) { |h| h.reduce(0) { |s, y| break 3 }.tap { h[:n] = 1 } }
report(:next) { |h| h.sort_by { |k, v| next 0 if v == 1; -v }.tap { h[:n] = 1 } }
report(:raise) { |h| (h.reduce(0) { |s, y| raise "stop" } rescue 4).tap { h[:n] = 1 } }
report(:deleted) { |h| h.reduce([]) { |s, (k, v)| h.delete(:b); s << k } }
report(:deleted_first) { |h| h[:c] = 3; h.sort_by { |k, v| h.delete(:a); -v } }
report(:deleted_index) { |h| h.each_with_index.map { |(k, v), i| h.delete(:b); [k, v, i] } }
report(:nested) { |h| h.reduce(0) { |s, (k, v)| s + h.reduce(0) { |t, (l, w)| h.delete(:z); t + w } } }
report(:nested_add) { |h| h.reduce(0) { |s, (k, v)| h.sort_by { |l, w| -w }; h[:n] = 1; s } }

def built(h, out)
  h.each_with_index.map { |(k, v), i| out << k; [k, v, i] }.tap { h[:n] = 1 }
end
a = [{a: 1, b: 2}, 5][0]
o = []
p built(a, o), o, a

# other receivers in the same box
r = [[3, 1, 2], (1..4), {b: 1}]
seen = []
r.each do |x|
  p x.reduce { |s, y| seen << y; s }
  p x.sort_by { |y| seen << y; y.is_a?(Integer) ? -y : 0 }
  p x.each_with_index.map { |y, i| seen << i; [i, y] }
end
p seen
p [(1..), 3][0].each_slice(2) { |s| seen << s; break s if s[0] > 4 }
