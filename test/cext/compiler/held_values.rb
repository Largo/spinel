require_relative 'held_values'

# Values without an object of their own in the collector's sense (an Integer
# past the fixnum range, a Float past the flonum range, a Regexp), and one with.
# The boxes grow old, and minor collections no longer visit them.
def value(kind, i)
  case kind
  when :wide then 2**62 + i
  when :float then 1e300 * (i + 1)
  when :regexp then Regexp.new("r#{i}")
  when :string then "string #{i}"
  end
end

def churn
  junk = []
  40.times { |k| junk << "junk #{k}" << [k, k.to_s] << 2**62 + 1000 + k << 1e299 * (k + 1) }
  junk.size
end

[:wide, :float, :regexp, :string].each do |kind|
  boxes = []
  wrong = 0
  i = 0
  while i < 100
    boxes << HeldBox.new.put(value(kind, i))
    churn
    GC.start if i % 50 == 49
    boxes.each_with_index { |box, j| wrong += 1 unless box.get.inspect == value(kind, j).inspect } if i % 5 == 4
    i += 1
  end
  p [kind, wrong]
end

10.times do |i|
  got = [HeldValues.after_protect("a#{i}"), HeldValues.after_ensure("b#{i}"), HeldValues.after_raise("c#{i}"),
         HeldValues.after_catch("d#{i}", false), HeldValues.after_catch("e#{i}", true)]
  p got if i % 9 == 0
  raise got.inspect unless got.flatten.map { |s| s[0, 2] } == ["a#{i}", "b#{i}", "c#{i}", "c#{i}", "d#{i}", "e#{i}"]
end
