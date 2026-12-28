# gem: simdjson 1.0.1
require "simdjson"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

['{}', '[]', '[1,2,3]', '{"a":{"b":[true,false,null]},"c":-1.5e3}', '"text"', '12', '-7', 'true', 'null', '3.25',
 '[9223372036854775807,-9223372036854775808]', '[1e308,1e-308,0.1,-0.0,123456789.123]',
 '["","gr\u00fc\u00dfe","\\u00e9\\n\\t\\"\\\\\\/","\\ud83d\\ude00"]', " [ 1 , 2 ] \n", '{"a":1,"a":2}', '[[[[[1]]]]]'].each do |text|
  try("parse #{text.dump}") { Simdjson.parse(text) }
end
['', '[', '{"a"}', '[1,]', '{"a":1,}', 'nul', '[01]', '"\x01"', '["\xff"]', '[1] [2]', "{'a':1}", '[1e999]', 'NaN', '18446744073709551616'].each do |text|
  try("refuse #{text.dump}") { Simdjson.parse(text) }
end
try("encodings") { h = Simdjson.parse('{"k":"v"}'); [h.keys.first.encoding, h.values.first.encoding, h.keys.first.frozen?] }
try("class of the error") { begin; Simdjson.parse("["); rescue Simdjson::ParseError => e; [e.class, e.class.superclass]; end }
try("nil") { Simdjson.parse(nil) }
try("symbol") { Simdjson.parse(:a) }
try("no arguments") { Simdjson.parse }
try("version") { Simdjson::VERSION }
ROWS = (0...500).map { |i| %({"id":#{i},"name":"row #{i}","tags":["a","b#{i % 7}"],"score":#{i}.5,"ok":#{i.even?}}) }
try("a larger document") do
  rows = Simdjson.parse("[" + ROWS.join(",") + "]")
  [rows.size, rows.last, rows.sum { |r| r["score"] }, rows.count { |r| r["ok"] }, rows.map { |r| r["tags"][1] }.uniq]
end
try("again and again") { (0...300).sum { |i| Simdjson.parse(ROWS[i])["id"] } }
try("deep") { Simdjson.parse("[" * 1000 + "]" * 1000).flatten }
try("too deep") { Simdjson.parse("[" * 2000 + "]" * 2000) }
