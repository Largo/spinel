require_relative "api_lists"
L = ApiLists

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
class Listy
  def to_ary = [7, 8]
  def to_a = [9]
  def to_hash = {l: 1}
end
class Badly
  def to_ary = 5
  def to_hash = nil
end
ICE = [1, 2].freeze

try("assoc") { L.assoc_new(1, "b") }
try("cat") { L.ary_cat([0]) }
try("cat frozen") { L.ary_cat(ICE) }
try("concat") { a = [1]; [L.ary_concat(a, [2, "x"]).equal?(a), a] }
try("concat itself") { a = [1, 2]; L.ary_concat(a, a) }
try("concat to_ary") { L.ary_concat([1], Listy.new) }
try("concat type") { L.ary_concat([1], 5) }
try("concat frozen") { L.ary_concat(ICE, [3]) }
try("plus") { a = [1]; [L.ary_plus(a, [2.5]), a, L.ary_plus([1], Listy.new)] }
try("plus type") { L.ary_plus([1], nil) }
try("includes") { [L.ary_includes([1, "a", nil], "a"), L.ary_includes([1, 2.0], 2), L.ary_includes([1], nil)] }
try("join") { [L.ary_join([1, [2, "x"], nil, :y], ","), L.ary_join([1, 2], nil), L.ary_join([], ",")] }
try("join type") { L.ary_join([1, 2], 5) }
try("unshift") { a = [1]; [L.ary_unshift(a, "x").equal?(a), a] }
try("unshift frozen") { L.ary_unshift(ICE, 1) }
try("shift") { a = [1, 2]; [L.ary_shift(a), a, L.ary_shift([])] }
try("shift frozen") { L.ary_shift(ICE) }
try("replace") { a = [1]; [L.ary_replace(a, [2, 3]).equal?(a), a, L.ary_replace([1], Listy.new)] }
try("replace type") { L.ary_replace([1], 2) }
try("clear") { a = [1, "x"]; [L.ary_clear(a).equal?(a), a] }
try("clear frozen") { L.ary_clear(ICE) }
try("dup") { a = [1, [2]]; b = L.ary_dup(a); b << 3; [a, b, L.ary_dup(ICE).frozen?] }
try("each") { seen = []; a = [1, 2, 3]; r = L.ary_each(a) { |x| seen << x; a << 4 if x == 1 }; [seen, r.equal?(a)] }
try("each break") { L.ary_each([1, 2, 3]) { |x| break x * 10 if x == 2 } }
try("freeze") { a = [1]; [L.ary_freeze(a).equal?(a), a.frozen?] }
try("reverse") { a = [1, 2, 3]; [L.ary_reverse(a).equal?(a), a] }
try("reverse frozen") { L.ary_reverse(ICE) }
try("sort") { a = [3, 1, 2]; [L.ary_sort(a), a, L.ary_sort(%w[b a]), L.ary_sort([2.5, 1])] }
try("sort types") { L.ary_sort([1, "a"]) }
try("sort!") { a = [3, 1, 2]; [L.ary_sort_bang(a).equal?(a), a] }
try("sort! frozen") { L.ary_sort_bang(ICE) }
try("to_ary") { [L.ary_to_ary([1]), L.ary_to_ary(5), L.ary_to_ary(nil), L.ary_to_ary(Listy.new), L.ary_to_ary({a: 1})] }
try("to_s") { L.ary_to_s([1, "a", nil, :b]) }
try("check array") { [L.check_array_type([1]), L.check_array_type(5), L.check_array_type(nil), L.check_array_type(Listy.new), L.check_array_type({a: 1})] }
try("check array bad") { L.check_array_type(Badly.new) }
try("Array") { [L.Array([1]), L.Array(nil), L.Array(5), L.Array(Listy.new), L.Array({a: 1}), L.Array(1..3), L.Array("ab")] }
try("Array bad") { L.Array(Badly.new) }
try("delete_at") { a = [1, 2, 3]; [L.ary_delete_at(a, 1), L.ary_delete_at(a, -1), L.ary_delete_at(a, 9), a] }
try("delete_at frozen") { L.ary_delete_at(ICE, 0) }
try("resize") { [L.ary_resize([1, 2, 3], 5), L.ary_resize([1, 2, 3], 1), L.ary_resize([1, 2, 3], 3), L.ary_resize([1], 0), L.ary_resize([1.5], 2)] }
try("resize frozen") { L.ary_resize(ICE, 5) }
try("ptr") { [L.ary_ptr([1, "a", nil]), L.ary_ptr([])] }
try("ptr again") { L.ary_ptr_again((1..30_000).to_a) { |a| a[0] = "changed" } }

try("check hash") { h = {a: 1}; [L.check_hash_type(h).equal?(h), L.check_hash_type(5), L.check_hash_type(nil), L.check_hash_type(Listy.new), L.check_hash_type([[1, 2]]), L.check_hash_type(Badly.new)] }
try("Hash") { [L.Hash({a: 1}), L.Hash(nil), L.Hash([]), L.Hash(Listy.new)] }
try("Hash type") { L.Hash([1]) }
try("Hash type 5") { L.Hash(5) }
try("delete") { h = {a: 1, "b" => 2}; [L.hash_delete(h, :a), L.hash_delete(h, "b"), L.hash_delete(h, :none), h] }
try("delete default") { h = Hash.new(9); L.hash_delete(h, 1) }

try("fetch") { L.hash_fetch({a: 1}, :a) }
try("fetch none") { L.hash_fetch({a: 1}, :b) }
try("fetch none str") { L.hash_fetch({"a" => 1}, "b") }
try("set_ifnone") { h = {a: 1}; [L.hash_set_ifnone(h, 5).equal?(h), h[:zz], h.size] }
try("delete_if") { h = {a: 1, b: 2, c: 3}; [L.hash_delete_if(h) { |k, v| v == 2 || k == :c }.equal?(h), h] }
try("delete_if frozen") { L.hash_delete_if({a: 1}.freeze) { true } }
try("size") { h = {a: 1, "b" => nil, 3 => 2.5}; [L.hash_size(h), L.hash_size_num(h), L.hash_size({})] }
try("update_by") { h = {a: 1, b: 2}; [L.hash_update_by(h, {b: 3, c: 4}).equal?(h), h] }
try("update") { h = {a: 1, b: 2}; [L.hash_update(h, {b: 3, c: 4}).equal?(h), h] }
try("update frozen") { L.hash_update({a: 1}.freeze, {b: 1}) }
try("bulk_insert") { [L.hash_bulk_insert({}), L.hash_bulk_insert({a: 0})] }
def numbers = {1 => 1, 2 => 2, 3 => 3, 4 => 4, 5 => 5}
6.times { |way| try("foreach change #{way}") { L.hash_foreach_change(numbers, way) } }
try("foreach yield") { h = numbers; L.hash_foreach_change(h, 6) { |v| h.delete(v); h.delete(v - 1) if v.odd? } }
try("foreach then add") { h = numbers; L.hash_foreach_change(h, 5) rescue h[6] = 6; h }
try("foreach delete") { h = {a: 1, b: 2, c: 3, d: 4}; L.hash_foreach_delete(h) }

try("range") { [L.range_new(1, 3, false), L.range_new(1, 3, true), L.range_new("a", "c", false), L.range_new(nil, 3, false), L.range_new(1, nil, false), L.range_new(1.5, 2, true)] }
try("range bad") { L.range_new(1, "a", false) }
try("values") { [L.range_values(1..3), L.range_values(1...3), L.range_values("a".."b"), L.range_values(1..), L.range_values(..1), L.range_values([1, 2]), L.range_values(5)] }
[1..3, 1...3, 0..-1, 0...-1, -3..-2, 2.., ..2, 3..1, 5..9, 5..5, 6..7, -9..2, 9..10, -6..-1].each do |r|
  4.times { |err| try("beg_len #{r} #{err}") { L.range_beg_len(r, 5, err) } }
end
try("beg_len of no range") { L.range_beg_len([1, 2], 5, 1) }
try("beg_len type") { L.range_beg_len("a".."b", 5, 1) }

Point = Struct.new(:x, :y)
try("struct") { s = Point.new(1, "two"); [L.struct_members(s), L.struct_size(s), L.struct_s_members(Point), L.struct_aref(s, :x), L.struct_aref(s, "y"), L.struct_aref(s, 0), L.struct_aref(s, -1), L.struct_getmember(s, :y)] }
try("struct aset") { s = Point.new(1, 2); [L.struct_aset(s, :x, 5), L.struct_aset(s, 1, nil), L.struct_aset(s, "x", "z"), s.to_a] }
try("struct no member") { L.struct_aref(Point.new(1, 2), :z) }
try("struct aset no member") { L.struct_aset(Point.new(1, 2), "z", 1) }
try("struct index") { L.struct_aref(Point.new(1, 2), 2) }
try("struct low index") { L.struct_aref(Point.new(1, 2), -3) }
try("struct frozen") { L.struct_aset(Point.new(1, 2).freeze, :x, 3) }
