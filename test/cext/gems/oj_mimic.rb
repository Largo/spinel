# gem: oj 3.17.8
# Oj.mimic_JSON: from that call on the extension answers for the json gem.
require "oj"
require "bigdecimal"
require "ostruct"
require "stringio"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue Exception => e
  puts "#{name}: #{e.class}: #{e.message.lines.first.to_s.chomp}"
end

class Point
  attr_reader :x, :y
  def initialize(x, y) = (@x, @y = x, y)
  def to_json(*a) = {JSON.create_id => self.class.name, "x" => @x, "y" => @y}.to_json(*a)
  def self.json_create(h) = new(h["x"], h["y"])
end
class Plain
  def initialize = @a = 1
  def to_s = "plain"
end

try("before") { begin; JSON.generate([1]); rescue NameError; :undefined; end }
try("before to_json") { [1].to_json }
try("mimic_JSON") { Oj.mimic_JSON }
try("again") { Oj.mimic_JSON.equal?(JSON) }
try("generate") { JSON.generate({"a" => [1, 2.5, nil, true, "x\u00e9"], :b => {1 => 2}}) }
try("generate options") { JSON.generate({"a" => [1, {}]}, indent: "  ", space: " ", object_nl: "\n", array_nl: "\n") }
try("pretty_generate") { JSON.pretty_generate({"a" => [1, 2, {"b" => []}], "c" => {}}) }
try("fast_generate") { JSON.fast_generate([1, "a"]) }
try("parse") { JSON.parse('{"a":[1,2.5,null,true,"x\u00e9"],"b":{"c":{}}}') }
try("parse symbolize_names") { JSON.parse('{"a":{"b":1}}', symbolize_names: true) }
try("parse!") { JSON.parse!('[1,2]') }
try("parse error") { JSON.parse('{"a":') }
try("parse error class") { begin; JSON.parse("[1,"); rescue JSON::ParserError => e; e.class.ancestors.take(3); end }
try("nesting") { JSON.parse("[[[1]]]", max_nesting: 2) }
try("NaN") { JSON.generate([0.0 / 0]) }
try("NaN allowed") { JSON.generate([0.0 / 0], allow_nan: true) }
try("dump") { JSON.dump({"a" => nil}) }
try("dump io") { io = StringIO.new; JSON.dump([1, 2], io); io.string }
try("load") { JSON.load('[1,{"a":2}]') }
try("load proc") { seen = []; JSON.load('[1,{"a":2}]', proc { |x| seen << x }); seen }
try("load nil") { JSON.load(nil) }
try("[] string") { JSON["[1,2]"] }
try("[] object") { JSON[[1, "a"]] }
try("create_id") { JSON.create_id }
try("to_json builtin") { [1.to_json, 1.5.to_json, "a\n".to_json, nil.to_json, true.to_json, false.to_json, :s.to_json, [1, nil].to_json, {"a" => 1}.to_json] }
try("to_json object") { Point.new(1, [2]).to_json }
try("to_json plain") { Plain.new.to_json }
try("generate object") { JSON.generate([Point.new(1, 2), Plain.new]) }
try("create_additions") { r = JSON.parse('{"json_class":"Point","x":1,"y":2}', create_additions: true); [r.class, r.x, r.y] }
try("no additions") { JSON.parse('{"json_class":"Point","x":1,"y":2}') }
try("add_to_json") { Oj.add_to_json(Rational); s = JSON.generate(Rational(1, 3)); Oj.remove_to_json(Rational); s }
try("as_json") { [Rational(1, 2).as_json, Complex(1, 2).as_json, (1..3).as_json, BigDecimal("1.5").as_json, :a.as_json] }
try("ostruct as_json") { OpenStruct.new(a: 1).as_json }
try("json_create") { [Rational.json_create({"n" => 1, "d" => 2}), Range.json_create({"a" => [1, 3, false]})] }
try("state") { JSON.state.name }
try("Oj.dump compat") { Oj.dump({"a" => Point.new(1, 2)}, mode: :compat) }
try("Oj.generate") { Oj.generate({"a" => [1, 2]}) }
try("Oj.to_json") { Oj.to_json([1, nil, :a]) }
try("JSON::State") { JSON::State.new(indent: "  ").indent }
try("State generate") { JSON::State.new(indent: "  ", array_nl: "\n").generate([1, 2]) }
