# The block of to_h, map and their like runs during an iteration of the Hash,
# boxed or not: a new key is refused there, and the Hash takes one again once
# the call is over.
def pairs(h) = h.to_h { |k, v| h[5] = 1; [k, v] }
def try
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

try { pairs({ 1 => "x", 2 => :s }) }
try { pairs([[1, 2]]) }

h = [{ 1 => "x", 2 => :s }, 3][0]
try { h.to_h { |k, v| h[5] = 1; [k, v] } }
try { h.map { |k, v| h[5] = 1; [k, v] } }
try { h.flat_map { |k, v| h[5] = 1; [k, v] } }
try { h.to_h { |k, v| h[2] = 5; [k, v] } }
try { h.to_h { |k, v| k == 1 ? 5 : [k, v] } }
try { h.to_h { |k, v| h.delete(2); [k, v] } }
try { h.to_h { |k, v| h[7] = 1; break 7 } }
try { h }
h[6] = 1
try { h }

s = [{ a: 1, b: 2 }, 3][0]
try { s.to_h { |k, v| s[:c] = 1; [k, v] } }
try { s.to_h { |k, v| break 7 if v == 2; [k, v] } }
s[:d] = 4
try { s.to_h { |k, v| [v, k] } }

class Holder
  attr_accessor :h
end
w = Holder.new
w.h = 3
w.h = { a: 1, b: 2 }
try { w.h.to_h { |k, v| w.h[:c] = 1; [k, v] } }
try { w.h }

# an Array's block may add to it
def grow(list) = list.to_h { |k, v| list.push([9, 9]) if list.size < 4; [k, v] }
try { grow([[1, 2], [3, 4]]) }
try { grow({ 1 => 2 }) }

# a call that only takes entries out may run in the block, and the walk goes on
# with the ones that are left; rehash may not
def drop(h, x) = h.map { |k, v| h.delete_if { |a, b| a == x }; [k, v, h.size] }
def keep(h, x) = h.flat_map { |k, v| h.select! { |a, b| a != x }; [k] }
def pack(h) = h.map { |k, v| h.compact!; v }
[[{ 1 => 2, 3 => 4, 5 => 6 }, 3], [{ "a" => 1, "b" => 2 }, "a"], [{ "a" => "x", "b" => "y" }, "b"],
 [{ 1 => "x", 2 => "y" }, 1], [{ a: 1, b: "z" }, :b], [{ "a" => 1, "b" => :z }, "q"]].each do |h, x|
  try { drop(h.dup, x) }
  try { keep(h.dup, x) }
end
try { pack({ 1 => 2, 3 => nil, 5 => 6 }) }
try { pack({ "a" => nil, "b" => 2 }) }
def walk(h, x) = h.each { |k, v| puts k; h.reject! { |a, b| a == x } }
try { walk({ 1 => 2, 3 => 4, 5 => 6 }, 3) }
try { walk({ "a" => 1, "b" => 2 }, "a") }
def again(h) = h.map { |k, v| h.rehash }
try { again({ 1 => 2 }) }
try { again({ "a" => 1 }) }

# a Hash that lost entries before the walk: the gaps they left count for nothing
def gap(h) = h.tap { |x| x.delete(1); x.delete(3) }
def runs(h, log)
  [h.map { |k, v| log << k; [k, v] }, h.flat_map { |k, v| log << k; [k] }, h.filter_map { |k, v| log << k; v if k },
   h.to_h { |k, v| log << k; [v, k] }]
end
[{ 1 => 2, 3 => 4, 5 => 6, 7 => 8 }, { 1 => :a, "k" => 2, 3 => nil, 4 => 5 }, { 1 => 2, 3 => 4, "x" => 1 }].each do |h|
  log = []
  p runs(gap(h), log), log
end
