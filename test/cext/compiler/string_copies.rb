# frozen_string_literal: true
require_relative 'string_copies'

p Copies.getmem(+"a\0b")
text = +"h\u00e9llo"
[[0, 2], [1, 3], [-2, 2], [-5, 5], [-6, 1], [5, 1], [6, 1], [1, -1], [1, 0], [3, 100]].each do |beg, len|
  part = Copies.substr(text, beg, len)
  p [beg, len, part, part&.encoding.to_s]
end
bytes = "h\u00e9llo".b
p Copies.substr(bytes, 1, 2)
p Copies.substr(bytes, 1, 2).encoding.to_s
part = Copies.substr(text, 0, 2)
part << "?"
p [part, part.frozen?, text]

to = +"old"
same = Copies.replace(to, "n\u00e9w\0x")
p [to, to.bytesize, to.encoding.to_s, same.equal?(to)]
Copies.replace(to, "raw\xff".b)
p [to, to.encoding.to_s]
Copies.replace(to, "a much longer String than the one before it, past the inline room" * 3)
p to.bytesize
p Copies.replace(to, to).equal?(to)
p to.bytesize
begin
  Copies.replace("frozen", "x")
rescue FrozenError => e
  p e.class
end

source = "d\u00fcp".b
copy = Copies.dup_of(source)
p [copy, copy.encoding.to_s, copy.frozen?, copy.equal?(source)]
copy << "!"
p [source, copy]

p Copies.static_utf8
word = Copies.interned(+"word")
p [word, word.frozen?, word.encoding.to_s]
word = Copies.interned_binary(+"w\u00f6rd")
p [word, word.frozen?, word.encoding.to_s]

marked = +"\u00e9"
p Copies.set_binary(marked)
p [marked, marked.encoding.to_s]
p Copies.ascii_only(+"plain")
p Copies.ascii_only(+"pl\u00e9")
p Copies.moved

["", "abc", "gr\u00fc\u00dfe"].each do |start|
  ["", "xyz", "\u00e9", "raw\xff".b, "long \u00e9 " * 20].each do |more|
    [start.dup, start.b].each do |to|
      same = Copies.cat(to, more)
      p [same.equal?(to), to.encoding.to_s, to.bytesize, to.valid_encoding?, to.ascii_only?, to.length]
    end
    to = start.dup
    p [Copies.cat_utf8(to, more), to.encoding.to_s, to.valid_encoding?, to.ascii_only?]
  end
end
p [Copies.filled("h\u00e9"), Copies.filled("h\u00e9").encoding.to_s, Copies.filled("").encoding.to_s]
p Copies.cat_utf8("ascii".b, "\u00e9").encoding.to_s
begin
  Copies.cat_utf8("\xff".b, "\u00e9")
rescue Encoding::CompatibilityError => e
  p e.message
end
begin
  Copies.cat("frozen", "x")
rescue FrozenError => e
  p e.message
end

p [Copies.cmpint(1, 2), Copies.cmpint("b", "a"), Copies.cmpint(1.5, 1.5)]
[["x", 0], [1, "x"], [1, nil], ["x", :a], ["x", 1.5], [nil, true], [Object.new, [1]], ["x", 2**70]].each do |a, b|
  Copies.cmpint(a, b)
rescue ArgumentError => e
  p e.message
end
