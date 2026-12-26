# gem: escape_utils 1.3.0
require "escape_utils"
$stderr = $stdout # the deprecations, in the order of the output

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
try("version") { EscapeUtils::VERSION }

FUNCTIONS = %i[escape_html_once escape_xml escape_javascript unescape_javascript escape_uri unescape_uri escape_uri_component unescape_uri_component]
TEXTS = ["", "plain", "<some_tag attr=\"v\" b='x'/> & Branch", "a space+plus", "q1!2\"'w$5&7/z8)?\\", "http://www.homerun.com/a b?c=d&e=ü#f",
         "日本 まつもと", "%", "http%", "%3", "%zz", "a%20%20b%2Bc%E3%81%BE", "\n\r\t\b\f\v\0", "</script><!-- \u2028\u2029", "dont \\' \\\" \\/ \\n \\\\ \\u2028",
         "&<", "&amp;&lt;&x;", "&amp", "&!;", "&#0;", "&#10", "&#10000000000;", "&#xf0;", "&#xf0", "&#x;", "&#xfoo;", "&#;", "&#foo;", "foo&amp;bar",
         "]]>", "a\x01b", "a\u00a0b\u{1F600}", "\\"].freeze
FUNCTIONS.each do |name|
  TEXTS.each { |s| try("#{name} #{s.inspect}") { EscapeUtils.public_send(name, s) } }
end
(0..127).each_slice(16) do |codes|
  s = codes.pack("U*")
  try("ascii #{codes.first}") { FUNCTIONS.map { |name| EscapeUtils.public_send(name, s) } }
end
try("there and back") { (1..127).all? { |c| EscapeUtils.unescape_uri_component(EscapeUtils.escape_uri_component(c.chr)) == c.chr } }

# what comes back
try("encodings") { FUNCTIONS.map { |name| EscapeUtils.public_send(name, "<a b='%20'>\n").encoding } }
try("the same object") { s = +"plain"; FUNCTIONS.map { |name| EscapeUtils.public_send(name, s).equal?(s) } }
try("binary") { FUNCTIONS.map { |name| r = EscapeUtils.public_send(name, "<a>\n%20\xff".b); [r, r.encoding] } }
try("latin 1") { EscapeUtils.escape_uri("gr\xfc".dup.force_encoding("ISO-8859-1")) }
try("utf-16") { EscapeUtils.escape_html_once("a".encode("UTF-16LE")) }
FUNCTIONS.each { |name| [nil, :sym, 12, ["a"]].each { |v| try("#{name} #{v.inspect}") { EscapeUtils.public_send(name, v) } } }
class Text
  def to_s = "it's \"me\""
end
try("to_s") { EscapeUtils.escape_javascript(Text.new) }
try("no to_str") { EscapeUtils.escape_uri(Text.new) }
try("sizes") { [0, 1, 7, 8, 9, 1000, 100_000].map { |n| FUNCTIONS.map { |name| EscapeUtils.public_send(name, "<%" * n).size } } }
try("arguments") { EscapeUtils.escape_xml }
try("two arguments") { EscapeUtils.escape_xml("a", "b") }

# a module to mix in
class Page
  include EscapeUtils
  def link(url, text) = "<a href=\"#{escape_uri(url)}\" onclick=\"f('#{escape_javascript(text)}')\">#{escape_xml(text)}</a>"
end
try("mixed in") { Page.new.link("/a b?c=<d>", "it's <b>") }
include EscapeUtils
try("at the top") { escape_uri_component("a/b?c d") }

# the string class
class SafeString < String
  def html_safe? = @html_safe == true
end
try("once") { EscapeUtils.escape_html_once_as_html_safe("&amp; <") }
try("class") { EscapeUtils.html_safe_string_class }
try("other class") { EscapeUtils.html_safe_string_class = Hash }
try("deprecated") { [EscapeUtils.escape_html("<a href='x'>\"&\""), EscapeUtils.unescape_html("&lt;&#39;&amp;"), EscapeUtils.escape_url("a b&c=ü"), EscapeUtils.unescape_url("a+b%26")] }
try("html_secure") { EscapeUtils.html_secure = true; EscapeUtils.html_secure }
try("as safe") { EscapeUtils.escape_html_as_html_safe("<x>") }
try("safe class") do
  EscapeUtils.html_safe_string_class = SafeString
  a = EscapeUtils.escape_html_once_as_html_safe("&amp; <")
  b = EscapeUtils.escape_html_as_html_safe("<x>")
  [EscapeUtils.html_safe_string_class, a, a.class, a.html_safe?, b, b.class, b.html_safe?]
end
module Helper
  extend EscapeUtils::HtmlSafety
end
try("HtmlSafety") { [EscapeUtils::HtmlSafety.escape_once(:a) { |s| s * 2 }, Helper._escape_html("<a>")] }
