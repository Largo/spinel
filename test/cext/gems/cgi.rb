# gem: cgi 0.5.2
require "cgi/escape"

def try
  yield
rescue StandardError => e
  "#{e.class}: #{e.message}"
end

TEXTS = ["", "plain", "a < b && c > d", "'it' \"is\"", "é<\u{1f600}>", "a b+c/d?e=f&g~h-i_j.k", "100%", "\n\t\0", "日本語 text"]
TEXTS.each do |s|
  html, uri, component = CGI.escapeHTML(s), CGI.escape(s), CGI.escapeURIComponent(s)
  p html, uri, component
  p [CGI.unescapeHTML(html), CGI.unescape(uri), CGI.unescapeURIComponent(component)].all? { |back| back == s }
end
p [CGI.escapeHTML("é<"), CGI.escape("é"), CGI.unescape("%C3%A9"), CGI.unescapeHTML("&#233;")].map(&:encoding)

# entities and escapes written in other ways, and what is none
["&lt;&gt;&amp;&quot;&apos;&#39;", "&#65;&#x42;&#X43;&#x1F600;&#8364;", "&nbsp;&copy; &", "&lt &;&#;&#x;&#xZZ;", "&#1114112;&#x110000;&#99999999999999999999;",
 "a &amp;lt; b", "&#0065;", "&LT;"].each { |s| p CGI.unescapeHTML(s) }
["%41%62", "%4", "%zz%", "a+b%2Bc", "%E3%81%82", "%ff%fe", "%", "+"].each { |s| p CGI.unescape(s), CGI.unescapeURIComponent(s) }
p CGI.unescape("%FF").valid_encoding?, CGI.unescape("%FF").encoding
p CGI.unescape("%E9", Encoding::BINARY), CGI.unescape("%E9", Encoding::BINARY).encoding, CGI.unescapeURIComponent("%C3%A9+", "UTF-8")
p CGI.escape("\xE9\xFF".b), CGI.escapeHTML("\xE9<".b).bytes

# an unchanged String is copied, a frozen one read
s = "nothing here".freeze
p CGI.escapeHTML(s).equal?(s), CGI.escape("abc").frozen?, CGI.unescapeHTML(s), CGI.unescape(s), s
class Path
  def initialize(s) = @s = s
  def to_str = "/#{@s}"
end
p CGI.escape(Path.new("a b")), CGI.escapeHTML(Path.new("<x>"))
[nil, 12, :sym].each { |v| p try { CGI.escapeHTML(v) }, try { CGI.unescape(v) } }
p try { CGI.escape }, try { CGI.unescape("a", "UTF-8", 3) }, try { CGI.unescape("%41", "no-such-encoding") }

# the other names, the Ruby methods beside them, and the module in a class
p CGI.h("<a>"), CGI.escape_html("<a>"), CGI.unescape_html("&lt;a&gt;"), CGI.escape_uri_component("a b"), CGI.unescape_uri_component("a%20b")
p CGI.escapeElement('<BR><A HREF="url"></A>', "A", "IMG"), CGI.unescapeElement(CGI.escapeHTML('<BR><A HREF="url"></A>'), "A", "IMG")
class Page
  include CGI::Escape
  def link(name, to) = "<a href=\"#{escapeHTML(to)}?q=#{escape(name)}\">#{escapeHTML(name)}</a>"
end
puts Page.new.link("a & b", "/x\"y")

# long ones
big = "<é&>" * 20_000
p CGI.escapeHTML(big).size, CGI.unescapeHTML(CGI.escapeHTML(big)) == big, CGI.unescape(CGI.escape(big)) == big
