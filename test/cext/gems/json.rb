# gem: json 3.3.2
# options: --defer-refusals
# The two extensions alone. json.rb puts them to use by JSON.parser= and JSON.generator=, which replace constants and
# methods of core classes while the program runs; Spinel has a json library of its own for that.
require "json/ext/parser"
require "json/ext/generator"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

module JSON
  State = Ext::Generator::State   # what JSON.generator= does, for the to_json of json/common
end
Config = JSON::Ext::ParserConfig
State = JSON::Ext::Generator::State
def parse(text, opts = {}) = Config.new(opts).parse(text)

# the parser
TEXTS = ["null", "true", " [ ] ", "{}", "0", "-1", "12345678901", "-0.0", "1.5e3", "2E-2", "0.1", "123456789012345678901234567890",
         "1234567890.123456789012345678", "1e400", "\"\"", "\"abc\"", "\"\\u00e9\\ud83d\\ude00 \\n\\t\\\"\\\\\\/\"", "\"日本語\"",
         "[1, [2, [3]], {\"a\": {\"b\": [null, false]}}]", "{\"a\": 1, \"b\": 2, \"c\": {\"a\": 3}}", "\n\t[1,\r\n2]\n"]
TEXTS.each { |text| p parse(text) }
["", " ", "[1,", "{\"a\" 1}", "nul", "[1 2]", "\"abc", "01", "-", "1.", "[1,]", "{\"a\": 1,}", "\"\\x\"", "\"a\nb\"", "NaN", "Infinity", "-Infinity",
 "{1: 2}", "[1] 2", "\"\\ud83d\""].each { |text| try(text.inspect) { parse(text) } }
p parse("[1.5, 2]", decimal_class: nil), parse("{\"a\": [{\"b\": 1}]}", symbolize_names: true)
p parse("[NaN, Infinity, -Infinity]", allow_nan: true).map(&:to_s), parse("[1, 2,]", allow_trailing_comma: true)
p parse("[\"a\", {\"b\": \"c\"}]", freeze: true).then { |v| [v, v.frozen?, v[0].frozen?, v[1].frozen?] }
try("nesting") { parse("[" * 5 + "]" * 5, max_nesting: 4) }
try("deep") { parse("[" * 101 + "]" * 101) }
p parse("[" * 300 + "]" * 300, max_nesting: 0).flatten
p parse("[1, {\"a\": \"x\"}]", on_load: ->(v) { v.is_a?(Integer) ? v + 1 : v })
p parse("/* c */ [1, // x\n 2]", allow_comments: true)
try("comments") { parse("[1] // end") }
p parse("[\"a\tb\"]", allow_control_characters: true), parse("[\"\\q\"]", allow_invalid_escape: true)
p parse("{\"a\": 1, \"a\": 2}", allow_duplicate_key: true)
try("duplicate") { parse("{\"a\": 1, \"a\": 2}", allow_duplicate_key: false) }
try("not a String") { parse(12) }
try("bad UTF-8") { parse("[\"\xff\"]").first.valid_encoding? }
p JSON::Ext::Parser.parse("[1, 2]", nil), JSON::Ext::Parser.parse("{\"k\": 1}", {symbolize_names: true})
begin
  parse("[1,\n  2,\n  oops]")
rescue JSON::ParserError => e
  p e.message, e.line, e.column
end
text = "{\"list\": [#{(1..500).map { |i| "{\"id\": #{i}, \"name\": \"n#{i}\", \"f\": #{i}.25}" }.join(", ")}]}"
data = parse(text)
p data["list"].size, data["list"][499], data["list"].sum { |h| h["f"] }

# a parser that is fed
stream = JSON::ResumableParser.new
p stream.parse, stream.value?, stream.eos?
stream << "[1, 2"
p stream.parse, stream.partial_value?, stream.partial_value
stream << ", 3] {\"a\""
p stream.parse, stream.value?, stream.value, stream.rest
stream << ": true}"
p stream.parse, stream.value, stream.parsed_bytes, stream.eos?
stream << "[1, 2"
stream.parse
p stream.clear.class, stream.eos?, stream.partial_value?
(stream << "12 ").parse
p stream.value
try("fed wrong") { (stream << "[1 2]").parse }

# the generator
VALUES = [nil, true, false, 0, -7, 2**62, 123456789012345678901234567890, 1.5, -0.0, 1e100, 1e-5, 100.0, 1e16, "", "abc", "é\u{1f600}",
          "\"\\/\b\f\n\r\t\u0001\u007f", :sym, [], {}, [1, [nil, "x"]], {"a" => 1, b: [2], 3 => {}, nil => 4, 1.5 => 5}]
state = State.new
VALUES.each { |v| puts state.generate(v) }
class Point
  def initialize(x) = @x = x
  def to_s = "point #{@x}"
end
class Money
  def initialize(n) = @n = n
  def to_json(state = nil, *) = "{\"money\":#{@n}}"
end
puts state.generate([Point.new(1), Money.new(2), {Point.new(3) => Money.new(4)}])
pretty = State.new(indent: "  ", space: " ", object_nl: "\n", array_nl: "\n")
puts pretty.generate({"a" => [1, 2, {"b" => []}], "c" => {}, "d" => {"e" => nil}})
puts State.new(space_before: " ", space: "  ").generate({"a" => {"b" => 1}})
puts State.new(ascii_only: true).generate("é\u{1f600} </script>"), State.new(script_safe: true).generate("</script>\u2028")
puts State.new(allow_nan: true).generate([Float::NAN, Float::INFINITY, -Float::INFINITY])
[Float::NAN, Float::INFINITY].each { |f| try("generate #{f}") { State.new.generate([f]) } }
try("strict") { State.new(strict: true).generate([1, Point.new(1)]) }
try("strict symbol") { State.new(strict: true).generate({a: :b}) }
try("as_json") { State.new(strict: true, as_json: ->(v, _key) { v.to_s }).generate([Point.new(5), 1]) }
nested = []
101.times { nested = [nested] }
try("too deep") { State.new.generate(nested) }
p State.new(max_nesting: 0).generate(nested).size
try("bad string") { State.new.generate("\xff") }
try("binary string") { State.new.generate("abc".b) }
p State.new(sort_keys: ->(h) { h.sort.to_h }).generate({"b" => 1, "a" => {"d" => 1, "c" => 2}})
try("duplicate keys") { State.new(allow_duplicate_key: false).generate({"a" => 1, a: 2}) }
p State.generate([1, {"a" => 2}], {space: " "}, nil)
p State.generate([1], nil, nil)

s = State.new(indent: "\t")
p s.indent, s.space, s.space_before, s.object_nl, s.array_nl, s.max_nesting, s.script_safe?, s.strict?, s.check_circular?, s.allow_nan?,
  s.ascii_only?, s.depth, s.buffer_initial_length, s.sort_keys, s.rfc8785?
s.indent = " "; s.space = ""; s.space_before = ""; s.object_nl = "\n"; s.array_nl = "\n"; s.max_nesting = 3; s.script_safe = true
s.strict = true; s.allow_nan = true; s.ascii_only = true; s.depth = 1; s.buffer_initial_length = 2048
p s.to_h, s.dup.to_h == s.to_h, s.configure(indent: "xx", max_nesting: 10).equal?(s), s.indent
try("indent") { s.indent = 5 }
try("max_nesting") { s.max_nesting = "a" }
try("configure") { s.configure(12) }
p State.from_state(nil).class, State.from_state({indent: "?"}).indent, State.from_state(s).equal?(s)

round = {"list" => (1..300).map { |i| {"i" => i, "s" => "é#{i}\n", "f" => i / 8.0, "n" => nil, "t" => i.even?} }}
back = parse(State.new.generate(round))
p back == round, State.new.generate(back).bytesize
