# A Range of Strings indexes nothing: the TypeError names the class of its
# ends, for [], slice and slice! on each kind of Array and on a String, and
# for a boxed receiver.
def try(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

try("slice") { [1, 2].slice("a".."b") }
try("[]") { [1, 2]["a".."b"] }
try("slice!") { [1, 2].slice!("a".."b") }
try("strings slice") { %w[a b].slice("a".."b") }
try("strings []") { %w[a b]["a".."b"] }
try("strings slice!") { %w[a b].slice!("a".."b") }
try("floats slice") { [1.5].slice("a".."b") }
try("floats []") { [1.5]["a".."b"] }
try("floats slice!") { [1.5].slice!("a".."b") }
try("mixed slice") { [1, "a"].slice("a".."b") }
try("mixed []") { [1, "a"]["a".."b"] }
try("mixed slice!") { [1, "a"].slice!("a".."b") }
try("endless") { [1, 2]["a"..] }
try("beginless") { [1, 2][.."a"] }
r = "a".."b"
try("held") { [1, 2][r] }

boxed = [[1, 2], ["a", 1], "text", 1]
try("boxed []") { boxed[0]["a".."b"] }
try("boxed slice") { boxed[0].slice("a".."b") }
try("boxed slice!") { boxed[0].slice!("a".."b") }
try("boxed mixed") { boxed[1]["a".."b"] }
try("boxed held") { boxed[0][r] }
try("boxed values_at") { boxed[0].values_at("a".."b") }
try("boxed store") { boxed[0]["a".."b"] = 1 }

s = +"hello"
try("string []") { s["a".."b"] }
try("string slice") { s.slice("a".."b") }
try("string slice!") { s.slice!("a".."b") }

t = Time.at(0)..Time.at(1)
try("times") { [1, 2][t] }
try("times slice") { %w[a b].slice(t) }
try("times boxed") { boxed[0][t] }

try("integers") { [1, 2, 3].slice(0..1) }
try("slice! integers") { [1, 2, 3].slice!(0..1) }
