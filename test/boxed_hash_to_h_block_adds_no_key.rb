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
