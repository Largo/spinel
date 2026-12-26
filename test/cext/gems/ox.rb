# gem: ox 2.14.30
require "ox"
require "date"
require "bigdecimal"
require "stringio"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError, NotImplementedError, SystemStackError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
def tree(n, depth = 0)
  pad = "  " * depth
  case n
  when Ox::Document then puts "#{pad}document #{n.attributes.inspect}"; n.nodes.each { |x| tree(x, depth + 1) }
  when Ox::Element then puts "#{pad}#{n.value} #{n.attributes.inspect}"; n.nodes.each { |x| tree(x, depth + 1) }
  when Ox::Instruct then puts "#{pad}?#{n.value} #{n.attributes.inspect} #{n.content.inspect}"
  when Ox::Node then puts "#{pad}#{n.class} #{n.value.inspect}"
  else puts "#{pad}#{n.inspect}"
  end
end

DOC = <<~XML
  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
  <!DOCTYPE note SYSTEM "note.dtd">
  <?style type="text/css" href="x.css"?>
  <!-- a comment -->
  <people count='2' note="a &lt; b">
    <person name="Pete" age="50"><first>Pete</first> tail &amp; more</person>
    <person name="Zoë" age="7">
      <first>Zoë</first>
      <empty/>
      <![CDATA[ raw <b> & c ]]>
    </person>
    <n:tag xmlns:n="urn:x" n:a="1">&#65;&#x42;&quot;</n:tag>
  </people>
XML

# the generic mode
tree(Ox.parse(DOC))
tree(Ox.load(DOC, mode: :generic))
tree(Ox.load("<a><b/></a>", mode: :generic))
try("dump doc") { Ox.dump(Ox.parse(DOC)) }
try("dump xml") { Ox.dump(Ox.parse(DOC), with_xml: true, indent: 1) }
try("dump tight") { Ox.dump(Ox.parse(DOC), indent: -1) }
try("dump cdata") { Ox.dump(Ox.load(DOC, mode: :generic, with_cdata: true), indent: 0) }
try("roundtrip") { d = Ox.parse(DOC); d == Ox.parse(Ox.dump(d)) }
try("limited") { Ox.dump(Ox.load("<top>\n<!-- c --><a x='1'>t</a></top>", mode: :limited)) }
try("strings keys") { Ox.load("<a b='1' c='2'/>", mode: :generic, symbolize_keys: false).attributes }
try("strip ns") { Ox.dump(Ox.load("<n:a><m:b n:x='1'>t</m:b></n:a>", mode: :generic, strip_namespace: true)) }
try("strip one ns") { Ox.dump(Ox.load("<n:a><m:b n:x='1'>t</m:b></n:a>", mode: :generic, strip_namespace: "n")) }
try("no convert") { Ox.load("<a>x &lt; y</a>", mode: :generic, convert_special: false).text }
[:skip_none, :skip_return, :skip_white, :skip_off].each do |skip|
  try(skip) { Ox.load("<a>  one\r\n   two  <b/> \r\n </a>", mode: :generic, skip: skip).nodes.map { |n| n.is_a?(String) ? n : n.value } }
end
try("bom") { Ox.parse("\xEF\xBB\xBF<a>é</a>").text }
try("encoding") { e = Ox.parse("<?xml version='1.0' encoding='UTF-8'?><a>é</a>").root; [e.text, e.text.encoding, e.text.valid_encoding?] }
try("big text") { Ox.parse("<a>#{'x' * 100_000}</a>").text.size }
try("deep") { d = Ox.parse("<a>" * 200 + "</a>" * 200); n = 0; e = d; while e; n += 1; e = e.nodes[0]; end; n }
["", "   ", "abc", "<a>", "<a></b>", "<a", "<a b></a>", "<a b='1></a>", "<a><b></a>", "<a>&bogus;</a>", "<a>&#xffffffffff;</a>", "<!-- never", "<![CDATA[ x"].each do |bad|
  try("bad #{bad}") { doc = Ox.parse(bad); doc.nil? ? nil : Ox.dump(doc) }
end
try("tolerant") { Ox.dump(Ox.load("<a><b>text</a>", mode: :generic, effort: :tolerant)) }
try("not a string") { Ox.parse(12) }
try("block parse") { out = []; Ox.load("<a>1</a><b>2</b>", mode: :generic) { |n| out << n.value }; out }

# building documents
doc = Ox::Document.new(version: "1.0", encoding: "UTF-8")
top = Ox::Element.new("top")
top[:name] = "sam\"ple<>&'"
top["str"] = 5
doc << top
mid = Ox::Element.new(:mid)
top << mid << "text & <more>" << Ox::Comment.new(" note ") << Ox::CData.new("a < b") << Ox::Raw.new("<raw/>")
inst = Ox::Instruct.new("go")
inst[:x] = "1"
top << inst << Ox::DocType.new("top")
try("built") { Ox.dump(doc, with_xml: true) }
try("built elem") { Ox.dump(top, indent: 4) }
try("margin") { Ox.dump(mid, margin: "##") }
try("no_empty") { Ox.dump(mid, no_empty: true) }
try("<< bad") { top << 5 }
try("reader") { [top.name, top[:name], top["name"], top["str"], top.nodes.size, doc.root.equal?(top)] }
try("eql") { [top == top.dup, mid == Ox::Element.new("mid"), mid.eql?(top)] }
try("raise in node") { e = Ox::Element.new("x"); e.nodes << Object.new; Ox.dump(e) }
try("invalid char") { e = Ox::Element.new("x"); e << "a\u0001b"; Ox.dump(e) }
try("invalid replaced") { e = Ox::Element.new("x"); e << "a\u0001b"; [Ox.dump(e, invalid_replace: ""), Ox.dump(e, invalid_replace: "?")] }

# Element's own Ruby
people = Ox.parse(DOC).root
try("locate") { [people.locate("person/first/^Text"), people.locate("person/@name"), people.locate("person[1]/@age"), people.locate("?/first").size] }
try("locate *") { [people.locate("*/first").size, people.locate("person[@name=Pete]").size, people.locate("person[-1]/@name"), people.locate("person/^CData").map(&:value)] }
try("locate bad") { people.locate("person[1/x") }
try("missing") { [people.person.first.text, people.person(1).first.text, people.count, people.person.name] }
try("missing raises") { people.nothing }
try("respond") { [people.respond_to?(:person), people.respond_to?(:count), people.respond_to?(:zzz)] }
try("each") { [people.each.map(&:value), people.each("person").map { |x| x[:name] }, people.each(age: "7").map { |x| x[:name] }] }
try("replace_text") { e = Ox.parse("<a>one<b/></a>"); e.replace_text("two"); Ox.dump(e) }
try("prepend") { e = Ox.parse("<a><b/></a>"); e.prepend_child(Ox::Element.new("z")); Ox.dump(e, indent: -1) }
try("remove") { e = Ox.parse("<a><b/><c x='1'/><c/></a>"); e.remove_children(e.nodes[0]); e.remove_children_by_path("c[1]"); e.remove_children_by_path("c/@x"); Ox.dump(e, indent: -1) }

# the hash modes
xml = "<top a='1'><b>x</b><b>y</b><c k='v'>t</c><d/><e><f>1</f></e></top>"
try("hash") { Ox.load(xml, mode: :hash) }
try("hash no attrs") { Ox.load(xml, mode: :hash_no_attrs) }
try("hash strings") { Ox.load(xml, mode: :hash, symbolize_keys: false) }
try("hash cdata") { Ox.load("<a><![CDATA[z]]></a>", mode: :hash, with_cdata: true) }
try("hash cdata2") { Ox.load("<a><b><![CDATA[z]]></b></a>", mode: :hash_no_attrs, with_cdata: true) }
try("key mods") { Ox.load("<Top Abc='1'><Bee>x</Bee></Top>", mode: :hash, element_key_mod: ->(k) { k.to_s.downcase }, attr_key_mod: ->(k) { k.to_s.upcase }) }
try("key mod sym") { Ox.load("<Top Abc='1'><Bee>x</Bee></Top>", mode: :hash, symbolize_keys: false, element_key_mod: :downcase, attr_key_mod: :upcase) }
try("key mod raises") { Ox.load("<a/>", mode: :hash, element_key_mod: ->(k) { raise ArgumentError, "mod #{k}" }) }
try("hash many") { h = Ox.load("<r>#{(1..500).map { |i| "<i n='#{i}'>v#{i}</i>" }.join}</r>", mode: :hash); [h[:r].size, h[:r][-1]] }

# object mode
class Sample
  attr_accessor :a, :b, :c
  def initialize(a, b, c) = (@a = a; @b = b; @c = c)
  def ==(o) = o.is_a?(Sample) && a == o.a && b == o.b && c == o.c
end
class Empty; end
class Oops < StandardError; end
Pair = Struct.new(:left, :right)
module Deep
  class Inner
    attr_accessor :v
  end
end
def back(o, **opts)
  s = Ox.dump(o, **opts)
  puts s
  Ox.parse_obj(s)
end
[nil, true, false, 0, 1, -1, 12_345_678_901, 2**62, 2**70, -2**80, 1.5, -0.25, 1e300, "", "plain", "a<b>&\"'", "é日本", "line\nbreak", :sym, :"odd sym",
 [], [1, [2, [3]]], {}, {"a" => 1, :b => [nil], 3 => {}}, 1..5, 1...5, "a".."c", 3r / 4, Complex(1, 2)].each do |v|
  try("obj #{v.class}") { r = back(v); [r, r == v, r.class] }
end
try("binary") { r = back("\x00\xff\x01".b); [r, r.bytes] }
try("sample") { s = Sample.new(1, "bee", ["x", :y, 7.0]); r = back(s); [r.class, r == s, r.a, r.b, r.c] }
try("nested") { s = Sample.new(Sample.new(1, 2, 3), {"k" => Sample.new(nil, nil, nil)}, Pair.new(1, [2])); r = back(s); [r == s, r.c.class, r.c.right] }
try("empty") { back(Empty.new).class }
try("deep class") { x = Deep::Inner.new; x.v = 5; r = back(x); [r.class, r.v] }
try("struct") { r = back(Pair.new("l", {r: 1})); [r.class, r.left, r.right, r == Pair.new("l", {r: 1})] }
try("class") { [back(Sample), back(String), back(Deep::Inner)] }
try("raised") { begin; raise Oops, "bad"; rescue Oops => e; s = Ox.dump(e); s.include?("Oops"); end }
try("regexp") { r = back(/a.c/i); [r.class, r] }
try("time") { t = Time.at(1_700_000_000, 123_456_789, :nsec); s = Ox.dump(t); [s, Ox.parse_obj(s) == Time.at(1_700_000_000, 123_456_000, :nsec), Ox.parse_obj(s).nsec] }
try("time neg") { t = Time.at(-5.5r); [Ox.dump(t), Ox.parse_obj(Ox.dump(t)) == t] }
try("time xsd") { t = Time.utc(2020, 2, 3, 4, 5, 6); s = Ox.dump(t, xsd_date: true); [s, Ox.parse_obj(s) == t] }
try("date") { d = Date.new(2020, 2, 29); s = Ox.dump(d); [s, Ox.parse_obj(s) == d, Ox.dump(d, xsd_date: true)] }
try("bigdecimal") { d = BigDecimal("1.25"); s = Ox.dump(d); [s, Ox.parse_obj(s) == d] }
try("circular") do
  a = []
  a << a << "s"
  s = Ox.dump(a, circular: true)
  r = Ox.parse_obj(s)
  [s, r[0].equal?(r), r[1]]
end
try("shared") { x = Sample.new(1, 2, 3); s = Ox.dump([x, x], circular: true); r = Ox.parse_obj(s); [s, r[0].equal?(r[1])] }
try("circular hash") { h = {"me" => nil}; h["me"] = h; r = Ox.parse_obj(Ox.dump(h, circular: true)); r["me"].equal?(r) }
try("doc in obj") { r = back(Sample.new(Ox::Element.new("in"), nil, nil)); [r.a.class, r.a.value] }
try("too deep") { a = []; 2000.times { a = [a] }; Ox.dump(a) }
try("undumpable") { Ox.dump($stdout) }
try("undumpable tolerant") { Ox.dump([$stdout, 1], effort: :tolerant, indent: -1) }
try("proc") { Ox.dump(proc { 1 }) }
try("with_dtd") { Ox.dump([1], with_dtd: true, with_xml: true, with_instructions: true) }
try("instruct") { s = Ox.dump([1], with_xml: true, with_instructions: true); Ox.load(s, mode: :object) }
try("unknown class") { Ox.load('<o c="No::Such"><i a="@x">1</i></o>', mode: :object) }
try("unknown tolerant") { Ox.load('<o c="NoSuch"><i a="@x">1</i></o>', mode: :object, effort: :tolerant) }
try("unknown struct") { Ox.load('<u c="NoSuch"/>', mode: :object) }
try("bad element") { Ox.load("<zz>1</zz>", mode: :object) }
try("bad number") { Ox.load("<i>12x</i>", mode: :object) }
try("bad struct index") { Ox.load('<u c="Pair"><i a="7">1</i></u>', mode: :object) }

# files
try("files") do
  Ox.to_file("ox-test.xml", [1, {"a" => "ü"}])
  text = File.read("ox-test.xml")
  r = [text, Ox.load_file("ox-test.xml", mode: :object)]
  File.write("ox-test.xml", DOC)
  r << Ox.load_file("ox-test.xml", mode: :generic).root.value
  File.delete("ox-test.xml")
  r
end
try("no file") { Ox.load_file("not-there.xml") }

# SAX
class Trace < Ox::Sax
  attr_reader :log
  def initialize = @log = []
  def instruct(t) = @log << [:instruct, t]
  def end_instruct(t) = @log << [:end_instruct, t]
  def attr(n, v) = @log << [:attr, n, v]
  def attrs_done = @log << [:done]
  def doctype(s) = @log << [:doctype, s]
  def comment(s) = @log << [:comment, s]
  def cdata(s) = @log << [:cdata, s]
  def text(s) = @log << [:text, s]
  def start_element(n) = @log << [:start, n]
  def end_element(n) = @log << [:end, n]
  def error(m, l, c) = @log << [:error, m, l, c]
end
class Values < Ox::Sax
  attr_reader :log, :kept
  def initialize = @log = []
  def start_element(n) = @name = n
  def attr_value(n, v) = @log << [n, v.as_s, v.as_sym, v.as_bool, v.empty?]
  def value(v)
    @kept = v
    @log << case @name
            when :i then v.as_i
            when :f then v.as_f
            when :t then v.as_time.to_i
            when :b then v.as_bool
            when :y then v.as_sym
            else v.as_s
            end
  end
end
class Placed < Ox::Sax
  attr_reader :log
  def initialize
    @log = []
    @pos = nil
    @line = nil
    @column = nil
  end
  def start_element(n) = @log << [n, @pos, @line, @column]
  def end_element(n) = @log << [:end, n, @pos, @line, @column]
end
def sax(handler, io, **opts)
  Ox.sax_parse(handler, io, **opts)
  handler.log
end
sax(Trace.new, StringIO.new(DOC)).each { |x| p x }
try("sax string") { sax(Trace.new, "<a x='1'>t</a>") }
try("sax strings") { sax(Trace.new, "<a x='1'>t</a>", symbolize: false) }
try("sax convert") { sax(Trace.new, "<a x='&lt;'>&amp;&#65;</a>", convert_special: true) }
try("sax no convert") { sax(Trace.new, "<a x='&lt;'>&amp;&#65;</a>", convert_special: false) }
try("sax skip") { [sax(Trace.new, "<a>  x\r\n  y </a>", skip: :skip_white), sax(Trace.new, "<a>  x\r\n  y </a>", skip: :skip_return), sax(Trace.new, "<a>  x\r\n  y </a>", skip: :skip_none)] }
try("sax errors") { sax(Trace.new, "<a><b></a><c x=1></c>") }
try("sax smart") { sax(Trace.new, "<html><p>one<p>two<br></html>", smart: true) }
try("sax ns") { sax(Trace.new, "<n:a n:b='1'/>", strip_namespace: true) }
try("sax values") { sax(Values.new, "<r><i>-42</i><i>99999999999999999999</i><f>1.5</f><b>TRUE</b><y>sym</y><s q='a&amp;b' e=''>x &amp; y</s><t>1700000000.5</t><t>2020-01-02T03:04:05.000000000+01:00</t></r>") }
try("sax bad int") { sax(Values.new, "<r><i>4z</i></r>") }
try("sax kept") { h = Values.new; sax(h, "<s>x</s>"); h.kept.as_s }
try("sax placed") { sax(Placed.new, "<a>\n  <b/>\n</a>") }
class Reader
  def initialize(s) = (@s = s; @at = 0)
  def read(n)
    return nil if @at >= @s.size
    r = @s[@at, [n, 7].min]
    @at += r.size
    r
  end
end
class Failing
  def initialize = @n = 0
  def readpartial(_n) = (@n += 1) > 2 ? raise(ArgumentError, "source broke") : "<a>"
end
try("sax reader") { sax(Trace.new, Reader.new("<a b='1'>hello world</a>")) }
try("sax failing") { sax(Trace.new, Failing.new) }
try("sax no io") { sax(Trace.new, 5) }
try("sax pipe") { r, w = IO.pipe; w << "<p><q/>#{'t' * 9000}</p>"; w.close; l = sax(Trace.new, r); [l.size, l[2].inspect, l[-2][1].size] }
try("sax file") { File.write("ox-sax.xml", DOC); l = File.open("ox-sax.xml") { |f| sax(Trace.new, f) }; File.delete("ox-sax.xml"); l.size }
class Raising < Ox::Sax
  def start_element(n) = raise(IndexError, "in #{n}")
end
try("sax raise") { Ox.sax_parse(Raising.new, "<a/>") }
try("sax deep") { h = Trace.new; sax(h, (0...100).map { |i| "<e#{i}>" }.join + (0...100).to_a.reverse.map { |i| "</e#{i}>" }.join); [h.log.size, h.log[-1], h.log[99]] }
try("sax html") { h = Trace.new; Ox.sax_html(h, "<html><body><p>a<b>c</b><img src='x'><br></body></html>"); h.log }
try("overlay") { o = Ox.sax_html_overlay; [o.size, o["table"], o["p"]] }
try("html overlay") do
  o = Ox.sax_html_overlay
  o["b"] = :off
  o["i"] = :block
  h = Trace.new
  Ox.sax_html(h, "<html><b>bold</b><i>no<u>x</u></i><u>y</u></html>", overlay: o)
  h.log
end

# Builder
try("builder") do
  b = Ox::Builder.new(indent: 2)
  b.instruct(:xml, version: "1.0", encoding: "UTF-8")
  b.doctype("top")
  b.comment(" hi ")
  b.element("one", a: "ack", "b" => "<back>")
  b.element("two")
  b.text("some <text> & \"such\"")
  b.pop
  b.void_element("br")
  b.cdata("a & b")
  b.raw("<x/>")
  b.element("three", {})
  pos = [b.line, b.column, b.pos, b.indent]
  b.close
  [b.to_s, pos]
end
try("builder block") { Ox::Builder.new(indent: -1) { |b| b.element(:a) { b.element(:b, x: 1.to_s) { b.text("t") } } } }
try("builder block raise") { Ox::Builder.new { |b| b.element(:a) { raise "inside" } } }
try("builder bad") { b = Ox::Builder.new; b.element("a"); b.pop; b.pop }
try("builder second root") { b = Ox::Builder.new; b.element("a"); b.pop; b.element("b"); b.close; b.to_s }
try("builder bad name") { Ox::Builder.new.element(5) }
try("builder indent=") { b = Ox::Builder.new; b.indent = -1; b.element("a"); b.element("b"); b.close; [b.indent, b.to_s] }
try("builder file") { Ox::Builder.file("ox-b.xml", indent: 1) { |b| b.element("f") { b.text("x") } }; s = File.read("ox-b.xml"); File.delete("ox-b.xml"); s }
try("builder io") { r, w = IO.pipe; b = Ox::Builder.io(w, indent: -1); b.element("io"); b.text("é"); b.close; w.close; r.read }
try("builder big") { b = Ox::Builder.new(indent: 0, size: 100); b.element("a"); 3000.times { |i| b.element("i", n: i.to_s); b.text("v#{i}"); b.pop }; b.close; [b.to_s.size, b.to_s[-20..]] }

# the defaults
d = Ox.default_options
try("defaults") { d }
try("set defaults") do
  Ox.default_options = d.merge(mode: :hash, indent: 0, symbolize_keys: false, encoding: "UTF-8", skip: :skip_none)
  r = [Ox.load("<a b='1'>x</a>"), Ox.dump([1]), Ox.default_options[:mode], Ox.default_options[:encoding]]
  Ox.default_options = d
  r + [Ox.default_options == d]
end
try("bad default") { Ox.default_options = {mode: :nope} }
try("bad default 2") { Ox.default_options = 5 }
Ox.default_options = d
try("version") { Ox::VERSION }
try("bag") { b = Ox::Bag.new(:@x => 5, :@y => [1]); [b.x, b.y, b.respond_to?(:x), b.respond_to?(:q), b == Ox::Bag.new(:@x => 5, :@y => [1])] }
try("bag missing") { Ox::Bag.new.nope }
try("errors") { [Ox::ParseError.ancestors.include?(Ox::Error), Ox::Error.superclass, Ox::InvalidPath.new(%w[a b]).message] }
