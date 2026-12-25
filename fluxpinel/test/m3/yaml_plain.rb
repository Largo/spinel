# YAML that src/yaml.c reads itself, and documents that it hands to the
# parser in Ruby.
require "yaml"

def show(v)
  case v
  when Hash then "{#{v.map { |k, x| "#{show(k)}=>#{show(x)}" }.join(", ")}}#{"F" if v.frozen?}"
  when Array then "[#{v.map { |x| show(x) }.join(", ")}]#{"F" if v.frozen?}"
  when String then "#{v.inspect}#{"F" if v.frozen?}"
  else v.inspect
  end
end

DOCS = [
  "a:\n- 1\n- 2\nb: x\nc:\n  - y\n  -\n  - z: 1\n    w: 2\n",
  "- - a\n  - b\n- c: 1\n  d:\n-\n-\n",
  "a: |\n  x\n\n   y\n\nb: >-\n  p\n  q\n\n   r\n  s\nc: >+\n  t\n\n\nd: |2-\n    u\n   v\ne: |\nf: |+\n\n\ng: 1",
  "a: \"x\\u00e9\\n  y\n   z\n\n  w\\\n    v\"\nb: 'it''s \\n'\nc: \"\\x41\\t\\\"\" # no\n",
  "a: [~, x y, 'q', \"r\", [1, 2.5], yes, a-b,\n    c ]\nb: [ ]\n",
  "a: one\n  two\n\n  three # c\nb: ! 'no'\nc: ! \"\"\nd: ! 'text here'\n",
  "1: a\nyes: b\n:k: c\n~: d\n1.5: e\n'2': f\nhttp://x: g\ne:f: h\n",
  "a: 0x1f\nb: 010\nc: 1_000\nd: 1e3\ne: 12:30\ng: .inf\nh: -\ni: -5\nj: 0 \nk: null\nl: Null\nm: Off\nn: nope\n" \
  "o: %d\np: ~\nq: 123456789012345678901234567890\nr: 1.\ns: +1\nt: :sym\nu: ':sym'\nv: é\nw: yesé\nx: 12 px\n",
  "# c\n---\n# d\na:   # e\n  # f\n  b: 1#x\n  c: x#y #z\n...\nrest: [\n",
  "a: 1\nb: 2\na: 3\n",
  "a: &x\n  b: 1\nc:\n  <<: *x\n  d: 2\n",
  "a: {b: 1, c: [d, {e: f}]}\nb: !!str 1\n",
  "a:\tb\n",
  "a:\r\n  b: 1\r\n",
  "\uFEFFa: 1\n",
  "text",
  "",
  "--- 5\n",
  "? a\n: b\n",
  "a: b: c\n",
  "a: 1\n  b: 2\n",
  "a: \"b\n",
  "a: 'b' c\n",
  "a: [1, 2\n",
  "a: @b\n",
].freeze

def attempt
  show(yield)
rescue Psych::Exception, Psych::SyntaxError => e
  e.class.name
end

DOCS.each_with_index do |doc, i|
  puts "#{i}: #{attempt { YAML.unsafe_load(doc) }}"
  puts "   #{attempt { YAML.unsafe_load(doc, symbolize_names: true, freeze: true) }}"
  puts "   #{attempt { YAML.safe_load(doc, aliases: true) }}"
end

# the text is not touched, and a deep document is read as well
doc = +"a: b\n"
YAML.load(doc)[+"a"] << "c"
p doc
deep = (0...300).map { |i| "#{" " * i}k#{i}:\n" }.join + "#{" " * 300}v\n"
h = YAML.load(deep)
n = 0
while h.is_a?(Hash)
  h = h.values.first
  n += 1
end
p [n, h]
