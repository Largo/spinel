# gem: redcarpet 3.6.1
require "redcarpet"
require "redcarpet/render_strip"
require "redcarpet/render_man"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
R = Redcarpet::Render
def html(text, render = {}, parse = {}) = Redcarpet::Markdown.new(R::HTML.new(render), parse).render(text)

ALL = {no_intra_emphasis: true, tables: true, fenced_code_blocks: true, autolink: true, strikethrough: true, underline: true,
       highlight: true, quote: true, lax_spacing: true, space_after_headers: true, superscript: true, footnotes: true}
DOC = <<'MD'
Title of it
===========

Second *level* `code`
---------------------

### Third __level__ & more ###

A paragraph with *emphasis*, **strong**, ***both***, _underlined_, ~~gone~~, ==marked==, "quoted" and 2^nd^(rd).
A hard  
break, `code <b>`, a [link](http://example.com "Title"), an ![image](/a.png "Alt"), <http://auto.example.com>, <me@example.com>.
Bare http://bare.example.com/x?y=1&z=2 and www.example.com and <span class="x">raw</span> &copy; 1 < 2.

* one
* two
    1. nested
    2. more

      with text

- loose

- list

> quote
> more
>> deep

    indented <code>
    block

```ruby
def x; end
```

~~~
plain
~~~

Left | Center | Right | None
:--- | :----: | ----: | ----
1    | *2*    | 3     | 4
a    | b      | c     | d

* * *

<div id="d">
block *html*
</div>

[ref]: http://ref.example.com 'Ref title'
A [reference][ref], another [ref] and foot[^1] note[^two].

[^1]: The first.
[^two]: The *second*
    goes on.
MD

try("version") { Redcarpet::VERSION }
puts html(DOC), "--- all"
puts html(DOC, {}, ALL)
ALL.each_key { |name| try(name) { html(DOC, {}, {name => true}) == html(DOC) } }
try("disable_indented") { html("    code\n\ntext", {}, disable_indented_code_blocks: true) }
try("no value") { html("a_b_c ~~x~~", {}, strikethrough: false, no_intra_emphasis: 1) }

RENDER = {filter_html: true, no_images: true, no_links: true, no_styles: true, escape_html: true, safe_links_only: true,
          with_toc_data: true, hard_wrap: true, xhtml: true, prettify: true}
RENDER.each_key { |name| puts "--- #{name}", html(DOC + "\n<style>x</style>\n\n[js](javascript:alert(1))\n", {name => true}, ALL) }
puts html(DOC, RENDER.except(:escape_html), ALL)
try("link attributes") { html("[a](/b) <http://c.d>", link_attributes: {rel: "nofollow", target: :_blank, "n" => 1, x: nil}) }
try("bad link attributes") { html("[a](/b)", link_attributes: "x") }
try("empty") { [html(""), html("\n"), html(" "), html("a")] }
try("unicode") { r = html("# Größe\n\nüber *日本*"); [r, r.encoding] }
try("binary") { r = html("a \xff b".b); [r, r.encoding] }
try("nul") { html("a\0b") }
try("long") { html(("word *em* " * 20_000)).size }
try("deep") { html(">" * 200 + " x").size }
try("many lines") { html((1..3000).map { |i| "* item #{i}\n" }.join).lines.size }

# TOC
try("toc") { Redcarpet::Markdown.new(R::HTML_TOC).render(DOC) }
[1, 2, 2..3, 1..1, 3..6].each { |n| try("toc #{n}") { Redcarpet::Markdown.new(R::HTML_TOC.new(nesting_level: n)).render("# a\n## b\n### c *d*\n# e <i>\n#### f\n") } }
try("toc escape") { Redcarpet::Markdown.new(R::HTML_TOC.new(escape_html: true)).render("# a <b>x</b>\n") }
try("toc data") { html("# a b\n# a b\n## `x` & <y>\n# 日本 x\n", with_toc_data: true) }

# the renderers of its Ruby side
try("xhtml") { Redcarpet::Markdown.new(R::XHTML).render("a  \nb\n\n![x](y)\n\n---\n") }
try("xhtml options") { Redcarpet::Markdown.new(R::XHTML.new(hard_wrap: true)).render("a\nb") }
try("smarty") { Redcarpet::Markdown.new(R::SmartyHTML).render("\"Quoted\" -- isn't it... 1/2 (c) (tm) --- 'x'") }
try("safe") { Redcarpet::Markdown.new(R::Safe, fenced_code_blocks: true).render("<b>x</b> [a](javascript:x)\n\n```ruby\na < 'b' & \"c\" /\n```\n") }
try("smartypants") { R::SmartyPants.render("<p>\"you're\" ``x'' 3/4ths 1/4 (r) a--b---c... <code>\"no\"</code> . . .</p>") }
try("postprocess") { R::SmartyPants.postprocess("it's") }
try("smarty type") { R::SmartyPants.render(nil) }
puts Redcarpet::Markdown.new(R::StripDown, ALL.except(:footnotes)).render(DOC)
try("strip footnotes") { Redcarpet::Markdown.new(R::StripDown, footnotes: true).render("a[^1]\n\n[^1]: b\n") }
puts Redcarpet::Markdown.new(R::ManPage, fenced_code_blocks: true).render("# T-x\n\n## S\n\n### u\n\n#### v\n\npara *e* **s** `c-d`\n\n1. a\n2. b\n\n* x\n* y\n\na  \nb\n")

# renderers of the program
class Everything < Redcarpet::Render::Base
  attr_reader :calls
  def initialize
    super
    @calls = []
  end
  %i[block_code block_quote block_html header list list_item paragraph table table_row footnotes footnote_def
     autolink codespan double_emphasis emphasis underline highlight quote image link raw_html triple_emphasis
     strikethrough superscript footnote_ref entity normal_text].each do |name|
    define_method(name) do |*args|
      @calls << [name, *args]
      "{#{name} #{args.map { |a| a.nil? ? "-" : a.to_s }.join("|")}}"
    end
  end
  def hrule = "{hr}"
  def linebreak = "{br}"
  def table_cell(text, align, header) = "{cell #{text} #{align.inspect} #{header.inspect}}"
  def doc_header = "{begin}\n"
  def doc_footer = "{end}\n"
  def preprocess(text) = text.gsub("Third", "3rd")
  def postprocess(text) = text + "(#{@calls.size})"
end
r = Everything.new
puts Redcarpet::Markdown.new(r, ALL).render(DOC)
try("calls") { r.calls.map(&:first).tally }
try("arguments") { r.calls.select { |c| %i[header list list_item autolink link image footnote_def footnote_ref block_code].include?(c.first) }.map { |c| c.map(&:class) }.uniq }
try("encodings") { r.calls.flatten.grep(String).map(&:encoding).uniq }

class Cells < Redcarpet::Render::HTML
  def table_cell(text, align) = "<#{align || "none"}>#{text}</>"
  def link(link, title, content) = content && title ? "#{content}->#{link}(#{title})" : nil
  def header(text, level) = "<h#{level + 1}>#{text.upcase}</h#{level + 1}>\n"
  def codespan(code) = nil
  def block_code(code, lang) = "<pre lang=#{lang.inspect}>#{code}</pre>"
  def normal_text(text) = text.reverse
end
puts Redcarpet::Markdown.new(Cells, ALL).render(DOC)
try("options") { Cells.new(a: 1).instance_variable_get(:@options) }
class Wrong < Redcarpet::Render::HTML
  def emphasis(text) = :"#{text}"
  def codespan(text) = raise(ArgumentError, "no code: #{text}")
  def double_emphasis(text) = throw(:done, text)
end
wrong = Redcarpet::Markdown.new(Wrong)
try("not a string") { wrong.render("*x*") }
try("raising") { wrong.render("a `y`") }
try("throwing") { catch(:done) { wrong.render("a **z** b") } }
try("goes on") { Redcarpet::Markdown.new(Wrong).render("fine") }
class Nested < Redcarpet::Render::HTML
  def block_quote(text) = "<q>#{Redcarpet::Markdown.new(Redcarpet::Render::HTML).render("*in* #{text}")}</q>"
  def paragraph(text) = "<p>#{text}</p>"
end
try("nested") { Redcarpet::Markdown.new(Nested).render("> a\n\nb") }
class Pre < Redcarpet::Render::HTML
  def preprocess(text) = text.start_with?("nil") ? nil : "*#{text}*"
end
try("preprocess") { m = Redcarpet::Markdown.new(Pre); [m.render("x"), m.render("nil")] }
class Mixed < Redcarpet::Render::HTML
  include Redcarpet::Render::SmartyPants
  def emphasis(text) = "<i>\"#{text}\"</i>"
end
try("mixin") { Redcarpet::Markdown.new(Mixed).render("*it's* \"x\"") }
class Options < Redcarpet::Render::HTML
  def paragraph(text) = "#{@options.keys.inspect} #{text}"
end
try("@options") { Redcarpet::Markdown.new(Options.new(hard_wrap: true), tables: true, x: 1).render("a") }

# objects
md = Redcarpet::Markdown.new(R::HTML.new, tables: true)
try("renderer") { [md.renderer.class, md.renderer.class.ancestors.first(3), md.class] }
try("again") { [md.render("a"), md.render("*b*"), md.render("a")] }
try("Base") { R::Base.new }
try("Base class") { Redcarpet::Markdown.new(R::Base) }
try("no renderer") { Redcarpet::Markdown.new("x") }
try("nil renderer") { Redcarpet::Markdown.new(nil) }
try("other class") { Redcarpet::Markdown.new(Object) }
try("bad options") { Redcarpet::Markdown.new(R::HTML, "x") }
try("bad render options") { R::HTML.new([]) }
try("render nil") { md.render(nil) }
try("render sym") { md.render(:a) }
try("no arguments") { Redcarpet::Markdown.new }

# the old API
try("compat") { RedcarpetCompat.new("a http://b.c\n\n~~d~~ <b>e</b>\n", :autolink, :strikethrough, :filter_html, :smart).to_html }
try("compat text") { m = Markdown.new("*x*"); m.text = "**y**"; [m.text, m.to_html(:ignored)] }

many = (0...300).map { |i| Redcarpet::Markdown.new(i.even? ? Mixed : R::HTML.new(link_attributes: {"n" => i.to_s})) }
try("many") { many.each_with_index.sum { |m, i| m.render("[a](b) *#{i}*").size } }
