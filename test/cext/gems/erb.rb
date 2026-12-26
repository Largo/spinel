# gem: erb 6.1.0
require "erb/escape"

def try
  yield
rescue StandardError => e
  "#{e.class}: #{e.message}"
end

p ERB::Escape.html_escape("a < b && c > d"), ERB::Escape.html_escape("\"it's\""), ERB::Escape.html_escape(""), ERB::Escape.html_escape("plain")
p ERB::Escape.html_escape("é<\u{1f600}>").encoding, ERB::Escape.html_escape("é<\u{1f600}>")
p ERB::Escape.html_escape("\xFF<".b).bytes, ERB::Escape.html_escape("\xFF<".b).encoding
p ERB::Escape.html_escape("<" * 3000).size, ERB::Escape.html_escape("&" * 70_000) == "&amp;" * 70_000

# what is no String is converted
class Page
  def initialize(name) = @name = name
  def to_s = "<#{@name}>"
end
class Broken
  def to_s = 12
end
class Tag < String; end
p [1, 2.5, nil, :"a&b", [1, "<"], {"k" => "&"}, Page.new("x"), Tag.new("<b>")].map { |v| ERB::Escape.html_escape(v) }
puts try { ERB::Escape.html_escape(Broken.new) }.sub(/0x\h+/, "XX")

# an unchanged String is answered as it came, a changed one is new
s = "nothing here"
t = "a&b"
p ERB::Escape.html_escape(s).equal?(s), ERB::Escape.html_escape(t).equal?(t), t
p ERB::Escape.html_escape(t).frozen?

# as a module's private method, included
class View
  include ERB::Escape
  def row(cells) = "<tr>#{cells.map { |c| "<td>#{html_escape(c)}</td>" }.join}</tr>"
end
puts View.new.row(["<a>", 1, nil, "x & y"])
p ERB::Escape.private_method_defined?(:html_escape) || ERB::Escape.method_defined?(:html_escape), ERB::Escape.respond_to?(:html_escape)
p try { ERB::Escape.html_escape }, try { ERB::Escape.html_escape("a", "b") }

# many at once
out = 0
2000.times { |i| out += ERB::Escape.html_escape("<#{i}> & '#{i}'").size }
p out
