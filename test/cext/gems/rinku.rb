# gem: rinku 2.0.6
require "rinku"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

try("version") { [Rinku::VERSION, Rinku::AUTOLINK_SHORT_DOMAINS, Rinku.skip_tags] }

TEXTS = [
  "", "plain", "http://www.rubyonrails.com", "Go to http://www.rubyonrails.com, please.", "http://api.rubyonrails.com/Foo.html", "www.rubyonrails.org",
  "WWW.example.com and Www.x.org", "http://www.rubyonrails.com/foo.cgi?trailing_equals=yes&foo=bar#anchor.", "(http://en.wikipedia.org/wiki/Texas_(disambiguation))",
  "http://foo.com/a(b)c) [http://foo.com] {http://foo.com}", "\"http://foo.com/a\"", "'http://foo.com'", "http://foo.com/a&quot;b&quot;", "http://foo.com/?a=1&amp;b=2;",
  "https://example.com:3000/x?y=z#q!", "ftp://ftp.example.com/f.tgz", "mailto:x@example.com", "irc://example.com", "http://", "http://foo", "http://foo/bar", "https://localhost:3000",
  "david@loudthinking.com", "a.b+c-d_e@sub.example.co.uk, x@y", "@foo.com foo@ a@b.c", "me@example.com.", "http://user@example.com/x",
  "<a href=\"http://www.example.com\">http://www.example.com</a> http://b.com", "<pre>http://a.com</pre><code>x@a.com</code> http://b.com", "<script>http://a.com</script>",
  "<img src=\"http://www.example.com/x.png\"> www.foo.com", "<p>www.foo.com</p>", "http://a.com<br>http://b.com", "<a>http://a.com", "<kbd>www.a.com</kbd ><b>www.c.com</b>",
  "http://m\u00fcller.example.com/stra\u00dfe?\u00e4", "\u65e5\u672c\u8a9ehttp://example.com/\u65e5\u672c\u3002\u7d42", "\u300chttp://example.com/a\u300d http://example.com\u3000x",
  "http://foo.com/bar,baz! http://foo.com/?!. www.a.b.c...", "http://example.com/__init__.py and http://a.com/%20x", "a\0b www.foo.com\0x", "http://x.com/\"quoted\"",
].freeze
TEXTS.each { |t| try(t.inspect) { Rinku.auto_link(t) } }
%i[all urls email_addresses].each { |m| try(m) { Rinku.auto_link("see www.a.com, http://b.com or c@d.com", m) } }

try("attributes") { Rinku.auto_link("www.a.com x@y.com", :all, "target=\"_blank\" class='x'") }
try("leading space") { Rinku.auto_link("www.a.com", :all, "  rel=nofollow") }
try("empty attributes") { Rinku.auto_link("www.a.com", :all, "") }
try("nil for all") { Rinku.auto_link("www.a.com", nil, nil, nil, nil) }
HTML = "<a>www.a.com</a><pre>www.b.com</pre><h1>www.c.com</h1><span class='x'>www.d.com</span> www.e.com"
try("skip nothing") { Rinku.auto_link(HTML, :all, nil, []) }
try("skip some") { Rinku.auto_link(HTML, :all, nil, %w[h1 span]) }
try("skip_tags=") do
  Rinku.skip_tags = ["pre"]
  r = [Rinku.skip_tags, Rinku.auto_link(HTML), Rinku.auto_link(HTML, :all, nil, ["h1"])]
  Rinku.skip_tags = nil
  r << Rinku.auto_link(HTML)
end
try("short domains") { ["http://foo/bar", "http://localhost", "www.foo", "a@b"].map { |t| Rinku.auto_link(t, :all, nil, nil, Rinku::AUTOLINK_SHORT_DOMAINS) } }

# the block
try("block") { Rinku.auto_link("Find ur favorite pokeman @ http://www.pokemon.com or a@b.com") { |url| "<b>#{url.upcase}</b>" } }
try("what it gets") { seen = []; Rinku.auto_link("www.a.com/\u00e4 x@y.com \u00e4") { |u| seen << [u, u.encoding, u.frozen?, u.class]; "" }.then { |r| [r, seen] } }
try("nested") { Rinku.auto_link("www.a.com www.b.com") { |u| Rinku.auto_link("(#{u})") { |v| v.sub("www.", "") } } }
try("a proc") { shorten = ->(u) { u[0, 8] + "..." }; Rinku.auto_link("http://example.com/very/long", :urls, "rel='x'", &shorten) }
try("a method") { Rinku.auto_link("www.a.com", &:reverse) }
try("no String") { Rinku.auto_link("www.a.com") { |u| nil } }
try("raises") { Rinku.auto_link("www.a.com") { |u| raise ArgumentError, "no #{u}" } }
try("next") { Rinku.auto_link("www.a.com") { |u| next "next" } }
def leave = Rinku.auto_link("www.a.com") { |u| return u }
try("return") { leave }
try("break") { Rinku.auto_link("www.a.com") { |u| break [u] } }
try("binary from the block") { Rinku.auto_link("www.a.com") { |u| "\xff".b } }
try("broken from the block") { Rinku.auto_link("www.a.com") { |u| "\xff" } }

# what comes back
try("the text itself") { s = "nothing here"; Rinku.auto_link(s).equal?(s) }
try("frozen") { [Rinku.auto_link("www.a.com".freeze).frozen?, Rinku.auto_link("x".freeze).frozen?] }
try("binary") { r = Rinku.auto_link("www.a.com \xff".b); [r, r.encoding] }
try("latin 1") { r = Rinku.auto_link("www.a.com \xfc".dup.force_encoding("ISO-8859-1")); [r, r.encoding, r.encode("UTF-8")] }
try("utf-16") { Rinku.auto_link("www.a.com".encode("UTF-16LE")) }
try("broken") { Rinku.auto_link("www.a.com \xff") }

# arguments
try("nil") { Rinku.auto_link(nil) }
try("a symbol") { Rinku.auto_link(:text) }
try("mode") { Rinku.auto_link("x", :none) }
try("mode string") { Rinku.auto_link("x", "all") }
try("attributes hash") { Rinku.auto_link("x", :all, 12) }
try("skip string") { Rinku.auto_link("x", :all, nil, "a") }
try("skip symbols") { Rinku.auto_link("x", :all, nil, [:a]) }
try("flags") { Rinku.auto_link("x", :all, nil, nil, "1") }
try("none") { Rinku.auto_link }
try("too many") { Rinku.auto_link("x", :all, nil, nil, 0, 1) }

try("large") do
  text = (1..2000).map { |i| "word www.site#{i}.com/path?x=#{i} <b>user#{i}@example.com</b>" }.join("\n")
  n = 0
  a = Rinku.auto_link(text)
  b = Rinku.auto_link(text) { |u| n += 1; u.swapcase }
  [a.size, b.size, n, a.scan("<a href=").size, b[-60..]]
end
