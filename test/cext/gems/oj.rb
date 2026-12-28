# gem: oj 3.17.8
require "oj"
require "stringio"
require "bigdecimal"
require "date"
require "tmpdir"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue Exception => e
  puts "#{name}: #{e.class}: #{e.message.lines.first.to_s.chomp}"
end
def out(name) = try(name) { yield.to_s.gsub(/0x\h{16}/, "0x") }

# ---- loading ----
MODES = [:strict, :compat, :null, :object, :custom, :rails, :wab]
DOC = '{"a":[1,-2,3.25,"x\u00e9\n",null,true,false],"b":{"c":{"d":[]}},"e":1e3,"":{}}'
MODES.each do |m|
  try("load #{m}") { Oj.load(DOC, mode: m) }
  %w[1 -17 1.5 "abc" null true [] {} [[[1]]]].each { |s| try("load #{m} #{s}") { Oj.load(s, mode: m) } }
end
try("strict_load") { Oj.strict_load(DOC) }
try("compat_load") { Oj.compat_load(DOC) }
try("object_load") { Oj.object_load('{"a":[1,2]}') }
try("wab_load") { Oj.wab_load('{"a":[1,2],"t":"2020-01-02T03:04:05.000000006Z"}') }
try("safe_load") { Oj.safe_load(DOC) }
try("symbol_keys") { Oj.load(DOC, mode: :strict, symbol_keys: true) }
try("symbolize_names") { Oj.load(DOC, mode: :compat, symbolize_names: true) }
try("comments") { Oj.load("/* one */ [1, // two\n 2]", mode: :strict) }
try("unicode") { Oj.load('["\ud83d\ude00","\u00df","\t\b\f\r\\\\ \/"]', mode: :strict) }
try("many docs") { docs = []; Oj.load('{"a":1} [2] 3 "x" ', mode: :strict) { |d| docs << d }; docs }
try("many docs pos") { docs = []; Oj.load("[1]\n[2,3]\n", mode: :strict) { |d, from, len| docs << [d, from, len] }; docs }

# errors with their positions
['', ' ', '{', '[1,2', '[1,]', '{"a"}', '{"a":}', '{"a":1,}', '{a:1}', '[1 2]', 'nul', 'tru', 'falsy', '"abc', '"\q"', '"\u12"', '[1}', '{"a":1]',
 '01', '-', '1.', '1e', '[1]]', "{\n  \"a\": [1,\n   x]\n}", "\"\\ud800x\""].each do |s|
  [:strict, :compat, :object, :custom].each { |m| try("bad #{m} #{s.inspect}") { Oj.load(s, mode: m) } }
end
try("error class") { [Oj::ParseError.superclass, Oj::Error.superclass, Oj::DepthError.ancestors.include?(Oj::Error), Oj::LoadError.superclass, Oj::MimicError.superclass] }
try("nil") { Oj.load(nil, mode: :strict) }
try("nil nilnil") { Oj.load(nil, mode: :strict, nilnil: true) }
try("empty_string") { Oj.load("", mode: :custom, empty_string: false) }
try("not a string") { Oj.load(12, mode: :strict) }
try("no arguments") { Oj.load }
try("deep") { Oj.load("[" * 900 + "]" * 900, mode: :strict).flatten }
try("too deep") { Oj.load("[" * 2000 + "]" * 2000, mode: :strict).flatten }

# numbers
%w[0 -0 9223372036854775807 9223372036854775808 -9223372036854775808 -9223372036854775809 123456789012345678901234567890
   0.1 -0.0 1.0e10 1E-7 123456789.123456789 1.7976931348623157e308 1e400 -1e400 0.12345678901234567890 1234567890123456789012.5].each do |n|
  [:strict, :compat, :custom].each { |m| try("num #{m} #{n}") { r = Oj.load(n, mode: m); [r.class, r.to_s] } }
end
[:bigdecimal, :float, :auto, :fast, :ruby].each do |how|
  try("bigdecimal_load #{how}") { r = Oj.load("[0.123456789012345678, 1.5]", mode: :custom, bigdecimal_load: how); r.map { |x| [x.class, x.to_s] } }
end
try("compat_bigdecimal") { Oj.load("[0.25]", mode: :compat, compat_bigdecimal: true).map(&:class) }
try("allow_nan") { Oj.load("[NaN,Infinity,-Infinity]", mode: :compat, allow_nan: true).map(&:to_s) }
try("no nan") { Oj.load("[NaN]", mode: :compat, allow_nan: false) }
try("max_integer_digits") { Oj.load("[12345678901]", mode: :strict, max_integer_digits: 10) }
try("integer_range") { Oj.dump([1, 2**40, -5], mode: :strict, integer_range: (-10..10)) }

# ---- dumping ----
VALUE = {"a" => [1, -2, 3.25, "x\u00e9\n\"\\/", nil, true, false], "b" => {"c" => {"d" => []}}, "" => {}, "big" => 2**70}
MODES.each do |m|
  out("dump #{m}") { Oj.dump(VALUE, mode: m) }
  out("dump #{m} indent") { Oj.dump(VALUE, mode: m, indent: 2) }
  [1, 1.5, "s", :sym, nil, true, [], {}, {1 => 2}, {a: 1}, {nil => 1}, 1..3, 0.1 + 0.2, 1e20, 1e-9, 100.0, 1e16].each { |v| out("dump #{m} #{v.inspect}") { Oj.dump(v, mode: m) } }
end
[0.0 / 0.0, 1.0 / 0, -1.0 / 0].each do |v|
  [:strict, :compat, :null, :object, :custom, :rails].each { |m| out("nan #{m} #{v}") { Oj.dump([v], mode: m) } }
  [:null, :strict, :word, :raise, :auto, :huge].each { |n| out("nan: #{n} #{v}") { Oj.dump([v], mode: :custom, nan: n) } }
end
[:newline, :json, :slash, :xss_safe, :ascii, :unicode_xss].each do |e|
  out("escape_mode #{e}") { Oj.dump("a/<b>&\u2028\u00e9\u{1f600}\x01\x7f", mode: :compat, escape_mode: e) }
end
out("not utf-8") { Oj.dump("\xff\xfe".dup.force_encoding("UTF-8"), mode: :strict) }
out("custom format") { Oj.dump({"a" => [1, {"b" => 2}]}, mode: :custom, space: " ", space_before: " ", object_nl: "\n", array_nl: "\n", indent_str: "\t") }
out("omit_nil") { Oj.dump({"a" => nil, "b" => 1, "c" => {"d" => nil}}, mode: :custom, omit_nil: true) }
out("omit_null_byte") { Oj.dump("a\0b", mode: :custom, omit_null_byte: true) }
[0, 5, 15, 16, 17].each { |n| out("float_precision #{n}") { Oj.dump([0.1234567890123456789, 100.0, 1.0 / 3], mode: :custom, float_precision: n) } }
out("float_format") { Oj.dump([1.23456789, 1000000.0], mode: :custom, float_format: "%0.3f", float_precision: 6) }
["0.1", "123456789012345678901234567890.5", "-1e-20", "NaN", "Infinity", "0"].each do |s|
  MODES.each { |m| out("bigdecimal #{m} #{s}") { Oj.dump([BigDecimal(s)], mode: m) } }
  out("bigdecimal_as_decimal #{s}") { Oj.dump([BigDecimal(s)], mode: :custom, bigdecimal_as_decimal: true) }
end
MODES.each { |m| out("rational #{m}") { Oj.dump([Rational(1, 3), Complex(1, -2)], mode: m) } }
T = Time.utc(2024, 2, 29, 12, 34, 56 + 789012345r / 1_000_000_000)
TZ = Time.at(1700000000, 123456789, :nsec, in: "+05:30")
MODES.each do |m|
  out("time #{m}") { Oj.dump([T, TZ], mode: m) }
  out("date #{m}") { Oj.dump([Date.new(2024, 2, 29)], mode: m) }
  out("datetime #{m}") { Oj.dump([DateTime.new(2024, 2, 29, 1, 2, 3, "+02:00")], mode: m) }
end
[:unix, :unix_zone, :xmlschema, :ruby].each do |f|
  [0, 3, 6, 9].each { |n| out("time_format #{f} #{n}") { Oj.dump([T, TZ], mode: :custom, time_format: f, second_precision: n) } }
end

# ---- objects ----
class Plain
  attr_accessor :x, :y
  def initialize(x, y) = (@x, @y = x, y)
end
class WithHash < Plain
  def to_hash = {"hash_x" => x, "y" => y}
end
class WithJson < Plain
  def to_json(*) = %{{"json_x":#{x.to_i}}}
end
class WithAsJson < Plain
  def as_json(*opts) = {"as_x" => x, opts: opts.size}
end
class WithRaw < Plain
  def raw_json(depth, indent) = %{["raw",#{depth},#{indent}]}
end
class Every < Plain
  def to_hash = {"hash" => x}
  def to_json(*) = '"json"'
  def as_json(*) = {"as" => x}
end
class Broken
  def to_json(*) = 5
  def to_hash = 7
  def as_json(*) = self
end
module Deep
  class Inner
    attr_reader :list
    def initialize(list) = @list = list
  end
end
Pair = Struct.new(:left, :right)
Keyed = Struct.new(:k, keyword_init: true)
class Failing < StandardError
  def initialize(msg, code) = (super(msg); @code = code)
end
class Empty; end
OBJECTS = [Plain.new(1, "two"), WithHash.new(1, [2]), WithJson.new(3, nil), WithAsJson.new(4, nil), WithRaw.new(5, nil), Every.new(6, nil),
           Deep::Inner.new([Plain.new(nil, :s), {a: Plain.new(1.5, 2)}]), Pair.new(1, Pair.new(nil, "r")), Keyed.new(k: 1), Failing.new("failed", 7), Empty.new, String, Deep]
OBJECTS.each do |o|
  MODES.each { |m| out("object #{m} #{o.class}") { Oj.dump({"o" => o}, mode: m) } }
  out("object flags #{o.class}") { Oj.dump(o, mode: :custom, use_to_json: true, use_as_json: false, use_to_hash: false, use_raw_json: false) }
  out("object to_hash #{o.class}") { Oj.dump(o, mode: :custom, use_to_hash: true) }
  out("object as_json #{o.class}") { Oj.dump(o, mode: :custom, use_as_json: true) }
  out("object raw_json #{o.class}") { Oj.dump([o], mode: :custom, use_raw_json: true, indent: 1) }
  out("object create_id #{o.class}") { Oj.dump(o, mode: :custom, create_ok: true, create_id: "^", use_to_json: false) }
end
[:compat, :custom, :rails].each { |m| out("broken #{m}") { Oj.dump(Broken.new, mode: m, use_to_json: true, use_to_hash: true) } }
out("ignore") { Oj.dump({"a" => Plain.new(1, 2), "b" => 3}, mode: :custom, ignore: [Plain]) }
out("ignore_under") { o = Plain.new(1, 2); o.instance_variable_set(:@_hidden, 1); Oj.dump(o, mode: :custom, ignore_under: true) }

# objects back from JSON
try("object load Plain") { o = Oj.load('{"^o":"Plain","x":1,"y":[2,{"^o":"Deep::Inner","list":[]}]}', mode: :object); [o.class, o.x, o.y[1].class, o.y[1].list] }
try("object load Struct") { Oj.load('{"^u":["Pair",1,{"^u":["Pair",null,"r"]}]}', mode: :object) }
try("object load Symbol") { Oj.load('[":a","~:b","^i",":a b"]', mode: :object) }
try("object load Time") { Oj.load('{"^t":1700000000.123456789}', mode: :object).then { |t| [t.to_i, t.nsec] } }
try("object load Time zone") { Oj.load('{"^t":1700000000.123456789e19800}', mode: :object).then { |t| [t.to_i, t.nsec, t.utc_offset] } }
try("object load class") { Oj.load('{"^c":"Deep::Inner"}', mode: :object) }
try("object load Exception") { e = Oj.load('{"^o":"Failing","~mesg":"failed","code":7,"~bt":null}', mode: :object); [e.class, e.message] }
try("object load key") { Oj.load('{"^#1":[1,"a"],":b":2}', mode: :object) }
try("object load Range") { Oj.load(Oj.dump(1..3, mode: :object), mode: :object) }
try("object load missing") { Oj.load('{"^o":"Missing::Thing","x":1}', mode: :object) }
try("object load auto_define") { o = Oj.load('{"^o":"Pretend::Thing","x":1}', mode: :object, class_cache: false, auto_define: false); [o.class, o.instance_variables] }
try("object round") { a = Oj.load(Oj.dump(OBJECTS[6], mode: :object), mode: :object); [a.list[0].x, a.list[0].y, a.list[1].keys, a.list[1].values[0].x] }
try("custom create") { o = Oj.load('{"^":"Plain","x":1,"y":2}', mode: :custom, create_ok: true, create_id: "^"); o.is_a?(Hash) ? o : [o.class, o.x] }
try("ignored class") { Oj.load(%({"^o":"#{Kernel}","x":1}), mode: :object) }

# circular references
CIRCULAR = {"a" => [1]}
CIRCULAR["self"] = CIRCULAR
CIRCULAR["a"] << CIRCULAR["a"]
out("circular object") { Oj.dump(CIRCULAR, mode: :object, circular: true) }
out("circular custom") { Oj.dump(CIRCULAR, mode: :custom, circular: true) }
try("circular load") { h = Oj.load('{"^i":1,"a":["^i2",1,"^r2"],"self":"^r1"}', mode: :object, circular: true); [h.keys, h["self"].equal?(h), h["a"][1].equal?(h["a"])] }
[:strict, :null, :custom, :rails].each { |m| out("circular off #{m}") { a = []; a << a; Oj.dump(a, mode: m) } }

# ---- options ----
DEFAULTS = Oj.default_options
try("default_options") { DEFAULTS.map { |k, v| "#{k}=#{v.inspect}" }.sort }
try("default_options=") { Oj.default_options = {mode: :compat, indent: 1}; [Oj.default_options[:mode], Oj.default_options[:indent], Oj.dump([1])] }
try("restored") { Oj.default_options = DEFAULTS; [Oj.default_options == DEFAULTS, Oj.dump({a: 1})] }
[{mode: :nope}, {mode: 1}, {indent: "x"}, {time_format: :nope}, {escape_mode: :nope}, {bigdecimal_load: :nope}, {nan: :nope}, {second_precision: "x"}, {circular: 3},
 {create_id: 3}, {float_format: "%0.30000000f"}, {unknown_option: 1}].each do |o|
  try("option #{o}") { Oj.dump([1.5], o) }
end
try("option keeps") { Oj.default_options[:mode] }
[:array_nl, :object_nl, :space, :space_before, :indent_str].each { |k| try("option #{k}") { Oj.dump({"a" => [1]}, mode: :custom, k => "=" * 20) } }

# ---- files and streams ----
Dir.mktmpdir do |dir|
  path = File.join(dir, "a.json")
  try("to_file") { Oj.to_file(path, {"a" => [1, 2]}, mode: :strict); File.read(path) }
  try("load_file") { Oj.load_file(path, mode: :strict) }
  try("load_file missing") { Oj.load_file(File.join(dir, "missing.json")) rescue $!.class }
  try("to_stream io") { File.open(path, "w") { |f| Oj.to_stream(f, [1, {"b" => nil}], mode: :compat) }; File.read(path) }
  try("load io") { File.open(path) { |f| Oj.load(f, mode: :strict) } }
  try("to_file object") { Oj.to_file(path, Plain.new(1, 2), mode: :object, indent: 2); File.read(path) }
  try("load_file object") { Oj.load_file(path, mode: :object).y }
  try("load_file bad") { File.write(path, "{\n  \"a\": x}"); Oj.load_file(path, mode: :strict) }
end
try("to_stream StringIO") { io = StringIO.new; Oj.to_stream(io, {"a" => 1}, mode: :strict); io.string }
try("load StringIO") { Oj.load(StringIO.new('{"a":[1]}'), mode: :strict) }
class Trickle   # a reader of a few bytes at a time
  def initialize(text) = (@text = text; @at = 0)
  def read(*) = (r = @text[@at, 7]; @at += 7; r.nil? || r.empty? ? nil : r)
end
try("load reader") { Oj.load(Trickle.new('{"abc":[1,2,3,{"d":"' + "e" * 50 + '"}]}'), mode: :strict) }
try("to_stream bad") { Oj.to_stream(3, {"a" => 1}) }

# ---- classes with a form of their own ----
class Odd
  attr_reader :v
  def initialize(v) = @v = v
  def self.make(v) = new(v)
end
try("register_odd") { Oj.register_odd(Odd, Odd, :make, "v"); s = Oj.dump(Odd.new([1, 2]), mode: :object); [s, Oj.load(s, mode: :object).v] }
try("register_odd_raw") { Oj.register_odd_raw(Odd, Odd, :make, "v"); Oj.dump(Odd.new("[1,2]"), mode: :object) }
try("register_odd bad") { Oj.register_odd(Odd, Odd, :make) }
try("add_to_json") { Oj.add_to_json(Rational, Complex); a = Oj.dump([1r, 2i], mode: :compat); Oj.remove_to_json(Rational, Complex); [a, Oj.dump([1r], mode: :compat)] }

# ---- Oj::Doc ----
SMALL = '{"a":[1,2.5,{"b":true}],"c":null,"d":"text","e":{"f":[[],{}]}}'
try("doc") do
  Oj::Doc.open(SMALL) do |doc|
    [doc.type, doc.size, doc.where?, doc.where, doc.path, doc.local_key, doc.type("/a"), doc.type("/a/1"), doc.type("/a/2"), doc.type("/c"), doc.type("/d"), doc.type("/x"),
     doc.fetch, doc.fetch("/a/1"), doc.fetch("/a/3/b"), doc.fetch("/c", :default), doc.fetch("/nope", :default), doc.fetch("/a/2"), doc.exists?("/a/2"), doc.exists?("/a/9")]
  end
end
try("doc walk") do
  seen = []
  Oj::Doc.parse(SMALL) do |doc|
    doc.each_leaf { |d| seen << [d.where?, d.fetch] }
    doc.each_child("/") { |d| seen << [:child, d.where?, d.local_key] }
    doc.each_child("/a") { |d| seen << [:child, d.where?, d.local_key] }
    doc.each_value("/a") { |v| seen << v }
    doc.move("/a/3")
    seen << doc.where? << doc.fetch("b") << doc.fetch("../1") << doc.local_key
    doc.move("..")
    seen << doc.where? << doc.home << doc.where?
    seen << doc.dump << doc.dump("/a") << doc.dump("/e/f")
  end
  seen
end
try("doc closed") { d = Oj::Doc.open("[1,2]"); r = [d.fetch("/1"), d.size]; d.close; r }
try("doc after close") { d = Oj::Doc.open("[1,2]"); d.close; d.fetch("/1") }
try("doc move bad") { Oj::Doc.open(SMALL) { |d| d.move("/nope") } }
try("doc parse error") { Oj::Doc.open('{"a":[1,}') { |d| d.size } }
try("doc not a string") { Oj::Doc.open(3) }
try("doc dup") { Oj::Doc.open("[1]") { |d| d.dup } }
try("doc big") { Oj::Doc.open("[" + (1..500).map { |i| "{\"n\":#{i},\"s\":\"#{"x" * (i % 70)}\"}" }.join(",") + "]") { |d| [d.size, d.fetch("/500/n"), d.fetch("/70/s").size] } }
Dir.mktmpdir do |dir|
  path = File.join(dir, "d.json")
  File.write(path, SMALL)
  try("doc open_file") { Oj::Doc.open_file(path) { |d| d.fetch("/e/f") } }
  try("doc dump file") { Oj::Doc.open(SMALL) { |d| d.dump("/a", path) }; File.read(path) }
end

# ---- writers ----
def write(w)
  w.push_object
  w.push_value(1, "one")
  w.push_key("two")
  w.push_value([1, {"x" => nil}])
  w.push_array("three")
  w.push_value("3")
  w.push_json('{"raw":true}')
  w.push_object
  w.pop
  w.pop
  w.push_json("[7]", "four")
  w.push_object("five")
  w.push_value(:sym, "s")
  w.pop_all
end
[0, 2].each do |indent|
  try("string writer #{indent}") { w = Oj::StringWriter.new(mode: :compat, indent: indent); write(w); w.to_s }
  try("stream writer #{indent}") { io = StringIO.new; w = Oj::StreamWriter.new(io, mode: :compat, indent: indent); write(w); w.flush; io.string }
end
try("stream writer buffering") { io = StringIO.new; w = Oj::StreamWriter.new(io, buffer_size: 20); w.push_array; 5.times { |i| w.push_value("v" * i) }; before = io.string.size; w.pop; w.flush; [before > 0, io.string] }
try("string writer modes") { [:strict, :null, :object, :custom, :wab].map { |m| w = Oj::StringWriter.new(mode: m); w.push_array; w.push_value(:a); w.push_value(1.5); w.pop; w.to_s } }
try("string writer reset") { w = Oj::StringWriter.new; w.push_array; w.push_value(1); w.reset; w.push_value(2); [w.to_s, w.raw_json, w.as_json] }
try("string writer as_json") { w = Oj::StringWriter.new(mode: :compat); write(w); w.as_json }
try("string writer many") { w = Oj::StringWriter.new; w.push_array; 2000.times { |i| w.push_value(i) }; w.pop; w.to_s.size }
try("writer key twice") { w = Oj::StringWriter.new; w.push_object; w.push_key("a"); w.push_key("b") }
try("writer key in array") { w = Oj::StringWriter.new; w.push_array; w.push_key("a") }
try("writer value without key") { w = Oj::StringWriter.new; w.push_object; w.push_value(1) }
try("writer pop empty") { Oj::StringWriter.new.pop }
try("writer key not a string") { w = Oj::StringWriter.new; w.push_object; w.push_key(1) }
try("writer pop with key") { w = Oj::StringWriter.new; w.push_object; w.push_key("a"); w.pop }
try("stream writer bad") { Oj::StreamWriter.new(3) }

# ---- callback parsers ----
class SajAll < Oj::Saj
  attr_reader :calls
  def initialize = @calls = []
  def hash_start(key) = @calls << [:hash_start, key]
  def hash_end(key) = @calls << [:hash_end, key]
  def array_start(key) = @calls << [:array_start, key]
  def array_end(key) = @calls << [:array_end, key]
  def add_value(value, key) = @calls << [:add_value, value, key]
  def error(message, line, column) = @calls << [:error, message, line, column]
end
class SajSome < Oj::Saj
  attr_reader :sum
  def add_value(value, key) = @sum = (@sum || 0) + (value.is_a?(Integer) ? value : 0)
  public :add_value
end
CALLS = '{"a":[1,-2.5,"s",null,true,false,{"b":[]}],"n":123456789012345678901234567890}'
try("saj_parse") { h = SajAll.new; Oj.saj_parse(h, CALLS); h.calls }
try("saj_parse io") { h = SajAll.new; Oj.saj_parse(h, StringIO.new("[1]")); h.calls }
try("saj_parse some") { h = SajSome.new; Oj.saj_parse(h, CALLS); h.sum }
try("saj_parse error") { h = SajAll.new; Oj.saj_parse(h, "[1,\n x]"); h.calls }
try("saj_parse unhandled error") { Oj.saj_parse(SajSome.new, "[1,\n x]") }
try("saj_parse raises") { h = SajAll.new; def h.add_value(v, k) = raise("stop at #{v}"); Oj.saj_parse(h, "[1]") }

class ScAll < Oj::ScHandler
  attr_reader :calls, :value
  def initialize = @calls = []
  def hash_start = (@calls << :hash_start; {})
  def hash_end = @calls << :hash_end
  def hash_key(key) = (@calls << [:key, key]; key.to_sym)
  def hash_set(h, key, value) = h[key] = value
  def array_start = (@calls << :array_start; [])
  def array_end = @calls << :array_end
  def array_append(a, value) = a << value
  def add_value(value) = @value = value
end
class ScFew < Oj::ScHandler
  attr_reader :keys
  def hash_start = nil
  def hash_set(h, key, value) = (@keys ||= []) << key
  public :hash_start, :hash_set
end
try("sc_parse") { h = ScAll.new; Oj.sc_parse(h, CALLS); [h.value, h.calls] }
try("sc_parse few") { h = ScFew.new; Oj.sc_parse(h, '{"a":1,"b":{"c":2}}'); h.keys }
try("sc_parse io") { h = ScAll.new; Oj.sc_parse(h, StringIO.new('{"x":[1]}')); h.value }
try("sc_parse error") { Oj.sc_parse(ScAll.new, '{"x":[1}') }
try("sc_parse many") { h = ScAll.new; def h.add_value(v) = (@all ||= []) << v; Oj.sc_parse(h, "[1] [2]"); h.instance_variable_get(:@all) }
try("sc_parse raises") { h = ScAll.new; def h.array_append(a, v) = raise(IndexError, "no #{v}"); Oj.sc_parse(h, "[1]") }

# ---- Oj::Parser ----
try("parser usual") { pr = Oj::Parser.new(:usual); [pr.parse(DOC), pr.parse("[1]"), pr.parse('"x"'), pr.load(StringIO.new('{"a":1}'))] }
try("parser usual options") { pr = Oj::Parser.new(:usual, symbol_keys: true, omit_null: true, decimal: :bigdecimal); pr.parse('{"a":null,"b":[0.1],"c":{"d":null}}').then { |h| [h.keys, h[:b][0].class, h[:c]] } }
try("parser usual get and set") do
  pr = Oj::Parser.new(:usual)
  pr.cache_keys = true
  pr.cache_strings = 10
  pr.cache_expunge = 2
  pr.capacity = 1000
  pr.symbol_keys = true
  [pr.cache_keys, pr.cache_strings, pr.cache_expunge, pr.capacity, pr.symbol_keys, pr.omit_null, pr.decimal, pr.create_id, pr.class_cache, pr.missing_class, pr.ignore_json_create, pr.raise_on_empty, pr.hash_class, pr.array_class]
end
[:auto, :bigdecimal, :float, :ruby].each { |d| try("parser decimal #{d}") { pr = Oj::Parser.new(:usual); pr.decimal = d; pr.parse("[1.25, 0.12345678901234567890123, 1e400]").map { |v| [v.class, v.to_s] } } }
class MyHash < Hash; end
class MyArray < Array; end
try("parser classes") { pr = Oj::Parser.new(:usual); pr.hash_class = MyHash; pr.array_class = MyArray; r = pr.parse('{"a":[1,[2]],"b":{}}'); [r.class, r["a"].class, r["a"][1].class, r["b"].class, r.to_a.size] }
class Created
  attr_reader :n
  attr_accessor :z
  def self.json_create(h) = new.tap { |c| c.z = h["n"] }
end
class Filled
  attr_reader :n, :list
end
try("parser create_id") { pr = Oj::Parser.new(:usual); pr.create_id = "^"; a = pr.parse('[{"^":"Created","n":3},{"^":"Filled","n":4,"list":[{"^":"Filled","n":5}]}]'); [a[0].class, a[0].z, a[1].class, a[1].n, a[1].list[0].n] }
try("parser ignore_json_create") { pr = Oj::Parser.new(:usual, create_id: "^", ignore_json_create: true); pr.parse('{"^":"Created","n":3}').n }
try("parser missing class") { pr = Oj::Parser.new(:usual, create_id: "^"); pr.missing_class = :raise; pr.parse('{"^":"Missing","n":3}') }
try("parser missing ignore") { pr = Oj::Parser.new(:usual, create_id: "^"); pr.missing_class = :ignore; pr.parse('{"^":"Missing","n":3}') }
try("parser just_one") { pr = Oj::Parser.new(:usual); pr.just_one = true; [pr.just_one, pr.parse("[1] [2]")] }
try("parser raise_on_empty") { pr = Oj::Parser.new(:usual, raise_on_empty: true); pr.parse("  ") }
try("parser empty") { Oj::Parser.new(:usual).parse("  ") }
try("parser many keys") { pr = Oj::Parser.new(:usual, cache_keys: true); text = "{" + (0...400).map { |i| "\"key#{i % 390}\":#{i}" }.join(",") + "}"; [pr.parse(text).size, pr.parse(text)["key5"]] }
['[1,2', '[1,]', '{"a":1,}', '{"a"}', '[01]', '[1 2]', 'nul', '"abc', "[\n1,\n x]", ']', '["\\x"]', '1e'].each do |s|
  [:usual, :validate].each { |m| try("parser #{m} #{s.inspect}") { Oj::Parser.new(m).parse(s) } }
end
try("parser saj") { pr = Oj::Parser.new(:saj); h = SajAll.new; pr.handler = h; pr.parse(CALLS); [pr.handler.equal?(h), h.calls] }
try("parser saj options") { pr = Oj::Parser.new(:saj, handler: SajAll.new); pr.cache_keys = true; pr.cache_strings = 20; pr.parse('{"abc":"def"}'); [pr.cache_keys, pr.cache_strings, pr.handler.calls] }
try("parser saj partial") { pr = Oj::Parser.new(:saj); h = SajSome.new; pr.handler = h; pr.parse(CALLS); h.sum }
try("parser validate") { Oj::Parser.new(:validate).parse(DOC) }
try("parser default objects") { [Oj::Parser.usual.parse("[1]"), Oj::Parser.usual.equal?(Oj::Parser.usual), Oj::Parser.validate.parse("[1]"), Oj::Parser.saj.class] }
try("parser safe") { Oj::Parser.safe(max_depth: 3, max_array_size: 2, max_hash_size: 2, max_total_elements: 6).parse('{"a":[1,2]}') }
{"[[[[1]]]]" => {max_depth: 3}, "[1,2,3]" => {max_array_size: 2}, '{"a":1,"b":2,"c":3}' => {max_hash_size: 2}, "[1,[2,3],4]" => {max_total_elements: 3}}.each do |s, o|
  try("parser safe #{o}") { Oj::Parser.safe(**o).parse(s) }
end
try("parser safe error") { [Oj::Parser::DepthError.ancestors.take(3), Oj::Parser::ValidationError.superclass] }
try("parser safe bad limit") { Oj::Parser.safe(max_depth: "x") }
try("parser mode") { Oj::Parser.new(:nope) }
try("parser mode type") { Oj::Parser.new(3) }
try("parser option") { Oj::Parser.new(:usual).nope }
try("parser option set") { Oj::Parser.new(:usual, nope: 1) }
Dir.mktmpdir do |dir|
  path = File.join(dir, "p.json")
  File.write(path, DOC)
  try("parser file") { Oj::Parser.new(:usual).file(path) }
  File.write(path, "[" + (["12345678"] * 5000).join(",") + "]")
  try("parser big file") { Oj::Parser.new(:usual).file(path).sum }
  try("parser file missing") { Oj::Parser.new(:usual).file(path + "x") rescue $!.class }
end
try("parser string pieces") { Oj::Parser.new(:usual).load(Trickle.new('["' + "ab" * 40 + '",1234567890,true]')) }

# ---- Oj's own classes ----
try("Bag") { b = Oj::Bag.new(:@a => 1, :@b => [2]); [b.a, b.b, b.respond_to?(:a), b.respond_to?(:c)] }
try("Bag missing") { Oj::Bag.new({}).nope }
try("Bag eql") { [Oj::Bag.new(:@a => 1) == Oj::Bag.new(:@a => 1), Oj::Bag.new(:@a => 1).eql?(Oj::Bag.new(:@a => 2))] }
try("EasyHash") { h = Oj::EasyHash.new; h["a"] = 1; h.b = 2; [h.a, h[:b], h.fetch("a"), h.nope, h.respond_to?(:a)] }
try("load EasyHash") { h = Oj.load('{"a":{"b":[{"c":3}]}}', mode: :compat, hash_class: Oj::EasyHash); [h.class, h.a.b[0].c] }
try("hash_class array_class") { r = Oj.load('{"a":[{}]}', mode: :compat, hash_class: MyHash, array_class: MyArray); [r.class, r["a"].class, r["a"][0].class] }
try("CStack") { [Oj::CStack.class, Oj::VERSION] }
