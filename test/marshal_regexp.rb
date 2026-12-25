# Marshal of Regexps: the source, the options and the encoding, as CRuby
# writes them, and a Regexp of the same kind back.
def show(re)
  s = Marshal.dump(re)
  p s
  b = Marshal.load(s)
  p b, b == re, b.options == re.options, b.encoding == re.encoding
end

show(/abc/)
show(/a\/b[c-f]+/mix)
show(/a b # c/x)
show(/grün/)
show(/a/u)
show(/a/n)
show(/\xff/n)
show(/a/e)
show(/a/s)
show(//)
show(Regexp.new("x\0y"))
show(Regexp.new("\xff".b))

# one Regexp in two places is one object, and links past it count
a = /k(\d)/
s = "str"
d = Marshal.dump([a, a, { a => s }, s])
p d
b = Marshal.load(d)
p b, b[0].equal?(b[1]), b[2].keys[0].equal?(b[0]), b[3].equal?(b[2].values[0])
p "k7" =~ b[0], $1

# without an encoding beside it
p Marshal.load("\x04\b/\x06a\x00".b)
begin
  Marshal.load("\x04\b/\x0aa".b)
rescue ArgumentError => e
  p e.message
end
begin
  Marshal.load("\x04\bI/\x06(\x00\x06:\x06EF".b)
rescue RegexpError => e
  puts e.message
end

class Rule
  attr_reader :re, :name
  def initialize(re, name)
    @re = re
    @name = name
  end
end
r = Marshal.load(Marshal.dump(Rule.new(/^r.le$/i, "n")))
p r.re, r.name, r.re.match?("RULE")
