# gem: yajl-ruby 1.4.5
require "yajl"
require "yajl/version"
require "stringio"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

puts Yajl::VERSION, Yajl::MAX_DEPTH.is_a?(Integer)
p Yajl::ParseError.superclass, Yajl::EncodeError.superclass

DOC = '{"id": 7, "big": 123456789012345678901234567890, "neg": -12, "pi": 3.25, "exp": 1e3, "small": -2.5E-2,' \
      ' "yes": true, "no": false, "none": null, "text": "a\"b\\\\c\/d\n\t\u00e9\ud83d\ude00", "list": [1, [2, [3]], {}, []],' \
      ' "nested": {"a": {"b": {"c": [null]}}}}'

# parsing: a string, an IO, options
h = Yajl::Parser.parse(DOC)
h.each { |k, v| p [k, v] }
p h["text"].encoding, h["text"].valid_encoding?
p h == Yajl.load(DOC), h == Yajl.load(StringIO.new(DOC)), h == Yajl::Parser.new.parse(StringIO.new(DOC), 5)
p Yajl::Parser.parse(DOC, symbolize_keys: true).keys
p Yajl.load('{"a": {"b": 1}}', symbolize_names: true)
p Yajl::Parser.new(symbolize_keys: true).parse('{"clé": [{"x y": 1}]}')
["1", "[]", "{}", '"s"', " [1 , 2 ] ", "[1.0,1E+2,0,-0]", "[true,false,null]"].each { |s| try(s) { Yajl::Parser.parse(s) } }
try("comments") { Yajl::Parser.parse("[1, /* two */ 2] // end\n") }
try("no comments") { Yajl::Parser.parse("[1, /* two */ 2]", allow_comments: false) }
try("bad utf8") { Yajl::Parser.parse("[\"\xE9\"]", check_utf8: true) }
try("unchecked utf8") { Yajl::Parser.parse("[\"\xE9\"]", check_utf8: false)[0].bytes }

# errors of the parser
["{", "[1,,2]", '{"a" 1}', "[1 2]", "nope", '["\\q"]', "[1] [2]", "{\"a\": tru}", "[01]", '{a: 1}', "\"a\nb\""].each { |s| try(s.inspect) { Yajl::Parser.parse(s) } }
try("input") { Yajl::Parser.parse(12) }
try("options") { Yajl::Parser.new(3) }
try("buffer") { Yajl::Parser.new.parse(StringIO.new("[]"), "x") }
try("deep") { Yajl::Parser.parse("[" * (Yajl::MAX_DEPTH + 1)) }

# several documents: a block, a callback, chunks
seen = []
p Yajl::Parser.new.parse('{"a":1}{"b":[2]} [3]') { |doc| seen << doc }
p seen
seen = []
Yajl.load(StringIO.new('[1][2]' * 4), {}, 3) { |doc| seen << doc }
p seen
parser = Yajl::Parser.new(symbolize_keys: true)
try("no callback") { parser.parse_chunk("[") }
docs = []
parser.on_parse_complete = lambda { |doc| docs << doc }
DOC.each_char.each_slice(7) { |part| parser << part.join }
p docs.size, docs[0][:list], docs[0][:text], docs[0][:nested]
parser.parse_chunk('[1,')
parser << '2'
p docs.size
parser << ']{"k":'
parser << '"v"}'
p docs[1..]
try("nil chunk") { parser << nil }
try("bad chunk") { parser << "]" }
class Collector
  attr_reader :got
  def initialize; @got = []; end
  def done(doc) = @got << doc.size
end
c = Collector.new
parser = Yajl::Parser.new
parser.on_parse_complete = c.method(:done)
parser << "[1,2,3][][4]"
p c.got
try("raise in callback") { Yajl::Parser.new.parse("[1]") { |doc| raise ArgumentError, "got #{doc}" } }
class Reader
  def initialize(parts); @parts = parts; end
  def read(len, buffer)
    part = @parts.shift or return nil
    buffer.replace(part)
  end
end
p Yajl::Parser.new.parse(Reader.new(['{"r', 'ead"', ': [1, 2', '3]}']))

# encoding
class Point
  def initialize(x, y); @x, @y = x, y; end
  def to_json(*) = "{\"x\":#{@x},\"y\":#{@y}}"
end
class Named
  def to_s = "named \"one\""
end
class BadJson
  def to_json(*) = nil
end
VALUES = [nil, true, false, 0, -1, 1 << 40, 1 << 70, -(1 << 64), 1.5, -0.0, 1e100, "", "a\"b\\c/d\n\t\u0001é😀", :sym, [], {}, [1, [2, nil]],
          {"a" => {b: [1.25, {3 => 4}]}, nil => 1, 2.5 => :x}, Point.new(1, 2), Named.new]
VALUES.each { |v| puts Yajl::Encoder.encode(v) }
p Yajl.dump({"a" => [1, 2]}), Yajl::Encoder.encode("é").encoding
[Float::NAN, Float::INFINITY, -Float::INFINITY, [1, {"a" => Float::NAN}], BadJson.new].each { |v| try("encode") { Yajl::Encoder.encode(v) } }
p h == Yajl::Parser.parse(Yajl::Encoder.encode(h))
puts Yajl::Encoder.encode(h, pretty: true)
puts Yajl::Encoder.new(pretty: true, indent: "\t").encode({"a" => [1, {}], "b" => {"c" => []}})
puts Yajl.dump({"a" => [1]}, pretty: true, indent: "    ")
puts Yajl::Encoder.encode("<a href='/x'>&\u2028</a>"), Yajl::Encoder.encode("<a href='/x'>&\u2028</a>", html_safe: true),
     Yajl::Encoder.encode("<a href='/x'>&\u2028</a>", entities: true)
p Yajl::Encoder.new(terminator: "\n").encode([1]), Yajl::Encoder.new(terminator: nil).encode([1])
io = StringIO.new
encoder = Yajl::Encoder.new(terminator: ";")
p encoder.encode({"a" => 1}, io), encoder.encode([2], io)
Yajl::Encoder.encode([3], io)
Yajl.dump({"b" => nil}, io, pretty: true)
puts io.string
chunks = []
p Yajl::Encoder.new(terminator: nil).encode([1, 2]) { |chunk| chunks << chunk }
p chunks
chunks = []
encoder = Yajl::Encoder.new
encoder.on_progress = lambda { |chunk| chunks << chunk.size }
long = Array.new(3000) { |i| "item #{i}" }
rest = encoder.encode(long)
p chunks.size, chunks.sum + rest.size == Yajl::Encoder.encode(long).size
io = StringIO.new
Yajl::Encoder.encode(long, io)
p Yajl.load(io.string) == long
deep = []
inner = deep
(Yajl::MAX_DEPTH + 1).times { inner << []; inner = inner[0] }
try("deep") { Yajl::Encoder.encode(deep) }

# projection: only what the schema names
USERS = '{"users": [{"name": "k\u00e9 \"q\"", "company": {"id": 1}, "tags": ["a", {"b": [1]}]}, {"name": "j", "company": null}], "n": 3, "f": [1.5, -2, true, false, null]}'
[{"users" => {"name" => nil}}, {"users" => nil}, {"n" => nil, "f" => nil}, {}, nil, {"users" => {"tags" => nil, "company" => {"id" => nil}}}].each do |schema|
  p Yajl::Projector.new(StringIO.new(USERS)).project(schema)
end
p Yajl::Projector.new(StringIO.new(USERS), 8).project({"users" => {"company" => nil}})
["foo", "[,,,,]", "[::::]", '{"name": "k", "age":, 27}', '{"name":: 1}', '{"name": ', '{"name": 1 2}', '{1: 2}', "[1 2]", "[1,]", '{"name": 1,}', "3", ""].each do |s|
  try("project #{s}") { Yajl::Projector.new(StringIO.new(s)).project({"name" => nil}) }
end

# many small documents
total = 0
200.times { |i| total += Yajl::Parser.parse(Yajl::Encoder.encode({"i" => i, "s" => "x" * i}))["s"].size }
p total

# the to_json methods that one of the extension's own methods defines
Shape = Struct.new(:sides) do
  def to_s = "shape of #{sides}"
end
p Yajl::Encoder.enable_json_gem_compatability
[{"a" => [1, nil, "x"], sym: 2.5}, [1, [true]], "q\"é", 12, 2**70, 1.5, true, false, nil].each { |v| puts v.to_json }
puts true.to_json, false.to_json, nil.to_json, 7.to_json, "s".to_json, 0.5.to_json, [].to_json, {}.to_json
puts({"shape" => Shape.new(3)}.to_json)
