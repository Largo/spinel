# byteindex and byterindex through a nil guard, on a receiver that can be nil or something else.
a = ["abcb", nil]
s, none = a
p s&.byteindex("b", 0), s&.byteindex("b", 2), s&.byteindex("z", 0), none&.byteindex("b", 0)
p s&.byteindex("b"), none&.byteindex("b"), s&.byteindex(/c/), s&.byteindex(/c/, 3), none&.byteindex(/c/)
p s&.byterindex("b"), s&.byterindex("b", 2), s&.byterindex("z", 2), none&.byterindex("b")
p s&.byterindex(/b/, 2), none&.byterindex(/b/, 2)
at = s&.byteindex("b", 0)
p at.nil?, (at || 0) + 1
at = none&.byteindex("b", 0)
p at.nil?, (at || 0) + 1
p s&.byteindex("b", 0).to_s, none&.byteindex("b", 0).to_s

mixed = ["abc", 1, nil]
[mixed[0], mixed[2]].each { |v| p v&.byteindex("c", 0) }
begin
  p mixed[1]&.byteindex("c", 0)
rescue NoMethodError => e
  puts e.message
end
