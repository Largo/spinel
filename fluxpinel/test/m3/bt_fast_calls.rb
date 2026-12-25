# the backtrace of a builtin call that fx_fast_call answers or turns away:
# a call by an operator (<<, []=) has no entry of its own in CRuby, and a
# call by a name (push, key?) has one
def t
  yield
rescue => e
  puts e.class
  e.backtrace.each { |l| puts l.sub(/\A.*:(\d+):/, '\1:') }
end

class K
  def hash = raise("hash")
end

t { s = +"\u00e9"; s << "\xff".b }
t { h = { 1 => 2 }; h.key?(K.new) }
t { a = [1].freeze; a.push(1) }
t { [].freeze.push(1) }
p({ "a" => 1, 2 => nil }.then { |h| [h.key?("a"), h.key?(2), h.key?(:a), h.key?(nil)] })

# a key of a subclass of String can have an eql? of its own
class Boom < String
  def eql?(_) = raise("eql")
end
t { { "a" => 1 }.key?(Boom.new("a")) }
