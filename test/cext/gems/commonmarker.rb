# gem: commonmarker 0.23.11
require "commonmarker"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
CM = CommonMarker
EXT = %i[table tasklist strikethrough autolink tagfilter]
DOC = <<'MD'
# Heading *one* #

Second
------

A paragraph with *emph*, **strong**, ***both***, `code <b>`, ~~gone~~ and a hard  
break. A [link](http://example.com?a=1&b=2 "Ti \"tle\""), an ![image *alt*](/i.png "T"), <http://auto.example.com>, www.example.com.
Raw <b class="x">html</b> &amp; &copy; <script>x</script> "quotes" -- and...

* one
* two
    1. nested

    2. loose

- [ ] open
- [x] done

7. seven
8. eight

> quote
> > deep

    indented <code>

```ruby info
def x; end
```

| Left | Center | Right | None |
|:-----|:------:|------:|------|
| 1    | *2*    | 3     | 4    |
| a    | b      | c     | <d>  |

***

<div>
raw *block*
</div>

<iframe></iframe>

A footnote[^1] and [^two].

[^1]: The *first*.
[^two]: The second

    goes on.

[ref]: http://ref.example.com 'Ref'
[ref] ünïcödé 日本
MD

try("version") { CM::VERSION }
try("extensions") { CM.extensions.sort }
puts CM.render_html(DOC), "--- extensions"
puts CM.render_html(DOC, :DEFAULT, EXT)
CM::Config::OPTS[:render].each_key { |o| puts "--- render #{o}", CM.render_html(DOC, o, EXT) }
puts CM.render_html(DOC, %i[UNSAFE SMART FOOTNOTES HARDBREAKS], [:table])
CM::Config::OPTS[:parse].each_key { |o| try("parse #{o}") { CM.render_doc(DOC, o, EXT).to_html(:UNSAFE, EXT) } }

doc = CM.render_doc(DOC, %i[FOOTNOTES SMART], EXT)
puts doc.to_html(%i[UNSAFE FOOTNOTES], EXT)
puts doc.to_xml(:SOURCEPOS)
puts doc.to_commonmark, "---", doc.to_commonmark(:DEFAULT, 30), "---", doc.to_commonmark(:HARDBREAKS, 0)
puts doc.to_plaintext, "---", doc.to_plaintext(:DEFAULT, 20)
try("encodings") { [doc.to_html, doc.to_xml, doc.to_commonmark, doc.to_plaintext, CM.render_html("ü")].map(&:encoding) }
try("markdown_to_xml") { CM::Node.markdown_to_xml("*a*", 0, []) }

# walking the tree
def outline(node, depth = 0)
  attributes = %i[string_content url title header_level list_type list_start list_tight fence_info table_alignments].filter_map do |name|
    "#{name}=#{node.public_send(name).inspect}"
  rescue CM::NodeError
    nil
  end
  puts "#{"  " * depth}#{node.type} #{node.type_string} #{node.sourcepos.values.join(":")} #{attributes.join(" ")}"
  node.each { |child| outline(child, depth + 1) }
end
outline(doc)
try("walk") { doc.walk.map(&:type).tally }
try("walk block") { n = 0; doc.walk { |x| n += 1 if x.type == :text }; n }
try("each") { doc.each.map(&:type) }
try("Enumerable") { [doc.first.type, doc.map(&:type).size, doc.select { |x| x.type == :list }.size, doc.count, doc.to_a.last.type, doc.include?(doc.first_child)] }
try("siblings") do
  a = doc.first_child
  b = a.next
  [a.previous, b.previous.equal?(a), b.parent.equal?(doc), doc.last_child.next, doc.parent, a.equal?(doc.first_child), a == doc.first_child]
end
try("inspect") { CM.render_doc("*hi* [a](b)").inspect }
try("pp") { PP.pp(CM.render_doc("# x\n\n1. a\n2. b\n"), +"", 60) }

# changing it
doc = CM.render_doc("# The site\n\n*emph* GitHub [link](http://a.b \"t\") and https://www.github.com\n\n- a\n- b\n", :DEFAULT, [:autolink])
doc.walk do |node|
  case node.type
  when :text then node.string_content = node.string_content.gsub("GitHub", "CodeHub").upcase
  when :header then node.header_level += 1
  when :link
    node.url = "#{node.url}?x=1"
    node.title = "new & title"
  when :list
    node.list_type = :ordered_list
    node.list_start = 5
    node.list_tight = false
  end
end
puts doc.to_html
doc.walk do |node|
  next unless node.type == :link
  node.each { |child| node.insert_before(child) }
  node.delete
end
puts doc.to_html
doc.first_child.next.delete
puts doc.to_html
removed = CM.render_doc("a\n\nb\n\nc")
kept = removed.first_child.next
kept.delete
try("deleted") { [removed.to_html, kept.to_commonmark, kept.parent, kept.next, kept.first_child.string_content] }

# making one (to_html of a paragraph without a parent, or of such a footnote, is a crash of the C library's)
%i[document blockquote list list_item code_block html paragraph header hrule text softbreak linebreak code inline_html
   emph strong link image footnote_reference footnote_definition].each do |type|
  try("new #{type}") { n = CM::Node.new(type); [n.type, n.type_string, n.parent, n.first_child, n.to_xml, n.sourcepos.values] }
end
def node(type, *children, **set)
  n = CM::Node.new(type)
  set.each { |name, value| n.public_send(:"#{name}=", value) }
  children.each { |c| n.append_child(c.is_a?(String) ? node(:text, string_content: c) : c) }
  n
end
built = node(:document,
             node(:header, "Made", header_level: 2),
             node(:paragraph, "a <b> ", node(:emph, "c"), node(:softbreak), node(:link, "here", url: "http://x.y/ü z", title: "\"t\"")),
             node(:list, node(:list_item, node(:paragraph, "one")), node(:list_item, node(:paragraph, "two")), list_type: :ordered_list, list_start: 3, list_tight: true),
             node(:code_block, string_content: "x = 1\n", fence_info: "ruby"),
             node(:hrule))
puts built.to_html, built.to_commonmark, built.to_xml
try("prepend") do
  built.prepend_child(node(:paragraph, "first"))
  built.first_child.insert_after(node(:paragraph, "second"))
  built.last_child.insert_before(node(:html, string_content: "<hr>"))
  [built.to_html(:UNSAFE), built.map(&:type)]
end
try("move") { a = node(:document, node(:paragraph, "moved")); built.append_child(a.first_child); [a.to_html, built.last_child.to_html] }

# errors
try("bad type") { CM::Node.new(:strikethrough) }
try("type class") { CM::Node.new("text") }
try("no type") { CM::Node.new }
try("wrong child") { node(:text).append_child(node(:document)) }
try("wrong prepend") { node(:text).prepend_child(node(:paragraph)) }
try("wrong before") { node(:document).insert_before(node(:document)) }
try("wrong after") { node(:document).insert_after(node(:text)) }
try("itself") { d = node(:paragraph); d.append_child(d) }
text = node(:text, string_content: "x")
%i[url title header_level list_type list_start list_tight fence_info table_alignments].each { |name| try("text #{name}") { text.public_send(name) } }
try("string_content of a document") { node(:document).string_content }
{url: "x", title: "x", header_level: 1, list_type: :bullet_list, list_start: 1, list_tight: true, fence_info: "x", tasklist_item_checked: true}.each { |name, v| try("text #{name}=") { text.public_send(:"#{name}=", v) } }
try("header_level= 9") { node(:header).header_level = 9 }
try("header_level= x") { node(:header).header_level = "2" }
try("list_type= x") { node(:list).list_type = :other }
try("string_content= nil") { text.string_content = nil }
try("string_content= nul") { text.string_content = "a\0b" }
try("bad option") { CM.render_html("x", :NOPE) }
try("bad options") { CM.render_html("x", [:DEFAULT, :NOPE]) }
try("parse option") { CM.render_doc("x", :HARDBREAKS) }
try("option class") { CM.render_html("x", 1) }
try("no options") { CM.render_html("x", []) }
try("bad extension") { CM.render_html("x", :DEFAULT, [:nope]) }
try("extension class") { CM.render_html("x", :DEFAULT, ["table"]) }
try("extensions class") { CM.render_html("x", :DEFAULT, :table) }
try("node extension") { CM.render_doc("x").to_html(:DEFAULT, [:nope]) }
try("not text") { CM.render_html(nil) }
try("doc not text") { CM.render_doc(123) }
try("append nothing") { node(:document).append_child(nil) }
try("append a String") { node(:document).append_child("x") }
try("width") { CM.render_doc("a b c").to_commonmark(:DEFAULT, "x") }
try("frozen") { CM.render_html("*x*".freeze) }
try("sizes") { [CM.render_html(""), CM.render_html("\n"), CM.render_html("x" * 100_000).size, CM.render_html("*a* " * 20_000).size] }
try("nul") { CM.render_html("a\0b") }
try("invalid utf8") { CM.render_html("a\xffb", :VALIDATE_UTF8) }
try("deep") { CM.render_html("> " * 500 + "x").scan("<blockquote>").size }

# task lists
doc = CM.render_doc("- [ ] a\n- [x] b\n- c\n", :DEFAULT, [:tasklist])
try("tasks") { doc.first_child.map { |i| [i.type, i.type_string, i.tasklist_state, i.tasklist_item_checked?] } }
try("check") { doc.first_child.first_child.tasklist_item_checked = true; doc.first_child.last_child.tasklist_item_checked = true }
try("check two") { a, b, = doc.first_child.to_a; a.tasklist_item_checked = true; b.tasklist_item_checked = false; doc.to_html(:DEFAULT, [:tasklist]) }

# the renderers in Ruby
def render(renderer, text, options = :DEFAULT, extensions = EXT) = renderer.render(CM.render_doc(text, options, extensions))
puts render(CM::HtmlRenderer.new, DOC)
puts render(CM::HtmlRenderer.new(options: %i[UNSAFE SOURCEPOS GITHUB_PRE_LANG HARDBREAKS], extensions: EXT), DOC, :FOOTNOTES)
try("same") { %w[*a* #\ b >\ c 1.\ d\n2.\ e `f`].map { |t| render(CM::HtmlRenderer.new, t).chomp == CM.render_html(t).chomp } }
class Upper < CommonMarker::HtmlRenderer
  attr_reader :headers
  def initialize(**options)
    super
    @headers = []
  end
  def header(node)
    @headers << node.header_level
    block { out("<H", node.header_level + 1, " id=\"", @headers.size, "\">", :children, "</H>") }
  end
  def text(node) = out(escape_html(node.string_content.upcase))
  def link(node) = plain { out("[", :children, "](", escape_href(node.url), ")") }
  def table(node) = (out("{", node.table_alignments.inspect, "}\n"); super)
  def strikethrough(_) = out("<s>", :children, "</s>")
end
upper = Upper.new(options: :UNSAFE, extensions: EXT)
puts render(upper, DOC)
try("headers") { [upper.headers, upper.warnings.to_a, upper.in_plain, upper.in_tight] }
class Bare < CommonMarker::Renderer
  def paragraph(node) = block { out("[", :children, "]") }
  def text(node) = out(node.string_content)
end
try("bare") { render(Bare.new, "a\n\nb") }
bare = Bare.new
try("missing method") { render(bare, "a *b*") }
try("warnings") { bare.warnings.to_a }

# many trees, of which only a part is kept
nodes = (0...300).map { |i| CM.render_doc("# n#{i}\n\n* a *#{i}*\n* b\n").first_child.next.last_child }
GC.start
try("parts") { nodes.each_with_index.sum { |n, i| n.parent.parent.to_html.size + n.first_child.first_child.string_content.size + i } }
loose = (0...300).map { |i| d = CM.render_doc("p#{i}\n\nq"); n = d.first_child; n.delete; n }
GC.start
try("loose") { loose.map { |n| n.first_child.string_content }.each_with_index.all? { |s, i| s == "p#{i}" } }
