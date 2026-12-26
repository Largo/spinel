# gem: rdiscount 2.2.7.5
require "rdiscount"
require "markdown"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
OPTIONS = %i[smart filter_styles filter_html fold_lines footnotes generate_toc no_image no_links no_tables strict autolink safelink
             no_pseudo_protocols no_superscript no_strikethrough latex explicitlist md1compat]
DOC = <<'MD'
Title of it
===========

Second *level* `code`
---------------------

### Third __level__ & more ###

A paragraph with *emphasis*, **strong**, ***both***, ~~gone~~, 2^nd^ and a^(b c).
A hard  
break, `code <b>`, a [link](http://example.com "Title"), an ![image](/a.png "Alt"), <http://auto.example.com>.
Bare http://bare.example.com/x?y=1&z=2, [odd](foo:bar), [abbr](abbr:HTML) and <span class="x">raw</span> &copy; 1 < 2.
"Quoted" -- it's... (c) 1/2 3/4ths and $$x_1 * y_1 * z$$ and snake_case_word.

* one
* two
    1. nested
    2. more

       with text

- other list

1. x
2. y

a. alpha
b. beta

> quote
> more
>> deep

> %class%
> in a div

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
a    | b      | c     | <d>

=term=
    definition

* * *

<div id="d">
block *html*
</div>

<style>p { color: red }</style>

[ref]: http://ref.example.com 'Ref title'
A [reference][ref], another [ref][] and foot[^1] note[^two].

[^1]: The first.
[^two]: The *second*
    goes on.
MD

try("version") { RDiscount::VERSION }
puts RDiscount.new(DOC).to_html
OPTIONS.each { |option| puts "--- #{option}", RDiscount.new(DOC, option).to_html }
puts "--- all", RDiscount.new(DOC, *OPTIONS).to_html
puts "--- some", RDiscount.new(DOC, :smart, :footnotes, :generate_toc, :autolink).to_html
try("toc") { RDiscount.new(DOC, :generate_toc).toc_content }
try("toc off") { RDiscount.new(DOC).toc_content }
try("toc levels") { RDiscount.new("# a\n## b\n### c\n# d <e>\n", :generate_toc).toc_content }
try("toc empty") { RDiscount.new("x", :generate_toc).toc_content }

# the accessors
try("accessors") do
  r = RDiscount.new("\"a\" <b>c</b>", :smart)
  before = r.to_html
  r.smart = false
  r.filter_html = true
  [before, r.to_html, r.smart, r.filter_html, r.latex, r.text]
end
try("not true") { r = RDiscount.new("\"a\""); r.smart = 1; r.to_html }
try("arguments") { RDiscount.new("a").to_html(1, :two) }
try("unknown option") { RDiscount.new("a", :nope) }
try("text class") { RDiscount.new(nil).to_html }
try("text class of the toc") { RDiscount.new(12).toc_content }
try("no text") { RDiscount.new }
try("Markdown") { [Markdown, Markdown.new("*a*").to_html] }

# text of any kind
["", "\n", " ", "a", "a\n", "a\n\n\n", "\t\tcode", "*", "**", "[", "[a](", "`", "```\n", "<", "<b", "&amp;", "# ", "#", "a\0b", "\r\na\r\nb"].each do |s|
  try(s.inspect) { RDiscount.new(s).to_html }
end
try("utf-8") { r = RDiscount.new("# Größe\n\n*日本* ü").to_html; [r, r.encoding, r.valid_encoding?] }
try("binary") { r = RDiscount.new("a \xff *b*".b).to_html; [r, r.encoding] }
try("latin 1") { r = RDiscount.new("gr\xfc\xdfe *x*".dup.force_encoding("ISO-8859-1")).to_html; [r.encoding, r.encode("UTF-8")] }
try("long") { RDiscount.new("word *em* " * 20_000).to_html.size }
try("many") { RDiscount.new((1..2000).map { |i| "* item #{i}\n" }.join).to_html.lines.size }
try("quotes") { RDiscount.new(">" * 50 + " x").to_html.scan("<blockquote>").size }
try("frozen") { RDiscount.new("*x*".freeze).to_html }
try("unchanged") { s = +"*x*\r\n"; RDiscount.new(s, :smart).to_html; s }
try("shared") { s = "x *y* " * 100; RDiscount.new(s[6..]).to_html.size }

class Page < RDiscount
  attr_reader :asked
  def initialize(text)
    @asked = 0
    super(text, :smart, :generate_toc)
  end
  def text = (@asked += 1; super.upcase)
  def filter_html = @asked > 1
end
try("subclass") { p1 = Page.new("# a \"b\" <i>c</i>\n"); [p1.to_html, p1.to_html, p1.toc_content, p1.asked] }
class Raising < RDiscount
  def autolink = raise(ArgumentError, "asked for autolink")
end
try("raising") { Raising.new("a").to_html }
try("in a thread of calls") { (0...500).sum { |i| RDiscount.new("# n#{i}\n\n* *#{i}*\n", *(i.even? ? [:generate_toc] : [])).to_html.size } }
