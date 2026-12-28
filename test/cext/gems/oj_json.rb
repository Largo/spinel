# gem: oj 3.17.8
# The json library beside oj, in a program that never calls Oj.mimic_JSON:
# JSON keeps its own methods and classes, and Oj asks an object's #to_json.
require "oj"
require "json"
require "bigdecimal"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue Exception => e
  puts "#{name}: #{e.class}: #{e.message.lines.first.to_s.chomp}"
end

class Point
  attr_reader :x, :y
  def initialize(x, y) = (@x, @y = x, y)
  def to_json(*a) = {"x" => @x, "y" => @y}.to_json(*a)
end
class Plain
  def to_s = "plain"
end
V = {"a" => [1, 2.5, nil, true, "x\u00e9"], :b => {1 => Point.new(1, [2])}, "c" => Plain.new}

try("JSON.generate") { JSON.generate(V) }
try("JSON.pretty_generate") { JSON.pretty_generate(V) }
try("JSON.generate state") { JSON.generate({"a" => [1]}, indent: "  ", object_nl: "\n") }
try("JSON.generate classes") { JSON.generate([String, Point]) }
try("JSON.dump") { JSON.dump([1, {"a" => nil}]) }
try("to_json") { [V.to_json, 1.to_json, "a".to_json, nil.to_json, Point.new(1, 2).to_json] }
try("JSON.parse") { JSON.parse('{"a":[1,2.5,null]}') }
try("JSON.parse names") { JSON.parse('{"a":[1,2.5,null]}', symbolize_names: true) }
opts = {symbolize_names: true, max_nesting: 2}
try("JSON.parse options") { JSON.parse('{"a":[1]}', opts) }
try("JSON.parse nesting") { JSON.parse('{"a":[[1]]}', opts) }
try("JSON.parse!") { JSON.parse!('[NaN]').map(&:nan?) }
try("JSON.load") { JSON.load('[1, {"a": null}]') }
try("JSON.load proc") { JSON.load('[1, 2]', proc { |x| x.is_a?(Integer) ? x * 2 : x }) }
try("JSON::Parser") { JSON::Parser.new('{"a":1}', symbolize_names: true).parse }
try("JSON::Coder") { JSON::Coder.new { |x| x.to_s }.then { |c| [c.dump([Plain.new]), c.load("[1]")] } }
try("JSON error") { JSON.parse("[1,") rescue $!.class }

[:compat, :custom, :strict, :null, :object, :rails, :wab].each do |m|
  try("Oj.dump #{m}") { Oj.dump({"p" => Point.new(1, 2), "n" => [1, nil]}, mode: m).gsub(/0x\h+/, "0x") }
  try("Oj.load #{m}") { Oj.load('{"a":[1,{"b":null}]}', mode: m) }
end
try("Oj.dump use_to_json") { Oj.dump([Point.new(1, 2)], mode: :custom, use_to_json: true) }
try("Oj.to_json") { Oj.to_json({"a" => [1, Plain]}) }
try("Oj.compat_load") { Oj.compat_load('{"a":1.25e3}') }
try("Oj error") { Oj.load("[1,", mode: :compat) }
try("Oj::ParseError") { [Oj::ParseError.superclass, Oj::ParseError.ancestors.include?(JSON::ParserError)] }
try("round trip") { [JSON.parse(Oj.dump(V, mode: :compat)), Oj.load(JSON.generate(V), mode: :strict)].uniq.size }
