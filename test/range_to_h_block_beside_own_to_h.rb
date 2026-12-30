# The block of a Range's to_h that answers no pair raises to_h's own TypeError
# also in a program with a class that has a to_h.
class Own
  def to_h = { own: 1 }
end
def try(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

try("range") { (1..2).to_h { |e| "ab" } }
try("range number") { (1..2).to_h { |e| e } }
try("range pair") { (1..2).to_h { |e| [e, "ab"] } }
try("range three") { (1..2).to_h { |e| [e, 1, 2] } }
try("array") { [1, 2].to_h { |e| "ab" } }
try("array number") { [1, 2].to_h { |e| e } }
try("array pair") { [1, 2].to_h { |e| [e, "ab"] } }
try("hash") { { a: 1 }.to_h { |k, v| "ab" } }
try("hash pair") { { a: 1 }.to_h { |k, v| [v, k] } }
try("each") { [1, 2].each.to_h { |e| "ab" } }
try("strings") { ("a".."b").to_h { |e| 1.5 } }
try("own") { Own.new.to_h }
boxed = [(1..2), [3], { a: 1 }, Own.new, nil]
try("boxed range") { boxed[0].to_h { |e| "ab" } }
try("boxed array") { boxed[1].to_h { |e| "ab" } }
try("boxed hash") { boxed[2].to_h { |k, v| "ab" } }
try("boxed own") { boxed[3].to_h }
try("boxed nil") { boxed[4].to_h }
