# frozen_string_literal: true

# A String literal keeps its frozen String at its node.
def lit = "lit"
def other = "lit"
x = 3.times.map { lit }
p x.uniq, x.all? { |s| s.equal?(x[0]) }, lit.equal?(other), lit.frozen?, "lit".equal?(lit)
def bytes = "\xff\x00a"
2.times { p bytes.bytes, bytes.encoding, bytes.valid_encoding? }
def empty = ""
2.times { p empty, empty.equal?(""), empty.frozen? }
def adj = "a" "b"
2.times { p adj, adj.equal?("ab") }
def pick(s)
  case s
  when "one", "two" then 1
  when "three" then 3
  end
end
3.times { p pick("one"), pick(+"two"), pick("three"), pick("four"), pick(:one), pick(nil) }
2.times { p({ "k" => "v" }.map { |k, v| k + v }) }
f = -> { "in a proc" }
p f.call, f.call.equal?(f.call)
3.times { |i| p eval("'text' + '#{i}'") }
p __method__.inspect, "#{"a"}b", 2.times.map { +"mut" << "x" }
