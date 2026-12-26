# gem: fast_xs 0.8.0
require "erb"
require "cgi/escape"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
HTML = "<a href='x' title=\"t\">Fish & Chips</a>"
try("before") { [ERB::Util.h(HTML), CGI.escape("a b/\u00fc~"), CGI.escapeHTML(HTML), CGI.unescape("a+b%2F")] }

module Rack
  module Utils
    def escape(s) = "rack #{s}"
    def unescape(s) = "rack #{s}"
    def keep(s) = "kept #{escape(s)}"
    module_function :escape, :unescape, :keep
  end
end
require "fast_xs"
require "fast_xs_extra"

TEXTS = ["", "abc", "&", "<", ">", "\"", "'", "\x00", "\x0c", "\t\n\r", "\u{ffff}", "\xe7", "\xa9", "\x92", "\x80", "\xe2\x80\x99", "\xc2\xa9", "\u00a0\u3042\u{1f600}",
         "a\xffb<", HTML, "\u0080\u009f\u0081", "\u{10ffff}", "%41%zz%4%", "a+b%20c%2B%c3%bc", "a b/c?d=e&f~g-h_i.j*", "\u65e5\u672c"].freeze
TEXTS.each do |s|
  try("fast_xs #{s.inspect}") { s.fast_xs }
  try("binary #{s.inspect}") { r = s.b.fast_xs; [r, r.encoding] }
  try("html #{s.inspect}") { s.fast_xs_html }
  try("cgi #{s.inspect}") { [s.fast_xs_cgi, s.fast_xs_url, s.fast_uxs_cgi] }
end
try("all bytes") { b = (0..255).to_a.pack("C*"); [b.fast_xs, b.fast_xs_html == b.gsub(/[&<>"]/n) { |c| c.fast_xs }, b.fast_xs_cgi.fast_uxs_cgi == b, b.fast_xs_url.size] }
try("latin 1") { s = "\xa9<".dup.force_encoding("ISO-8859-1"); [s.fast_xs, s.fast_xs_html, s.fast_xs_cgi].map { |r| [r, r.encoding, r.valid_encoding?] } }
try("windows 1252") { s = "\x80".dup.force_encoding("CP1252"); r = s.fast_xs; [r, r.encoding] }
try("new strings") { s = "abc"; [s.fast_xs, s.fast_xs_html, s.fast_xs_cgi, s.fast_uxs_cgi].map { |r| [r.equal?(s), r.frozen?, r == s] } }
class Text < String
end
try("subclass") { r = Text.new("<x>").fast_xs; [r, r.class] }
try("arguments") { "x".fast_xs(1) }
try("nil") { nil.fast_xs }
try("send") { %i[fast_xs fast_xs_html fast_xs_cgi].map { |m| "<&>".public_send(m) } }
try("large") { s = "<\u00e4 &>" * 20_000; [s.fast_xs.size, s.fast_xs_html.size, s.fast_xs_cgi.size, s.fast_xs_cgi.fast_uxs_cgi == s] }

require "fast_xs_monkey_patcher"
try("CGI") { [CGI.escapeHTML(HTML), CGI.escape("a b/\u00fc~"), CGI.unescape("a+b%2F%C3%BC")] }
try("ERB::Util") { [ERB::Util.h(HTML), ERB::Util.html_escape(12), ERB::Util.u("a b/~"), ERB::Util.url_encode(:"a b")] }
try("Rack::Utils") { [Rack::Utils.escape("a b"), Rack::Utils.unescape("a+b"), Rack::Utils.keep("a b")] }
class View
  include ERB::Util
  def show(s) = "#{h(s)} #{u(s)}"
end
try("included") { View.new.show("<a b>") }
