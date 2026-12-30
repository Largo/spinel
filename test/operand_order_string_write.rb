# frozen_string_literal: true
# A String assigned in parentheses is an operand the arms of a builtin pass
# as it stands, in one C call: `x.sub((@s = "m"), @s.upcase)` read @s before
# the write. It runs into a temp where an operand after it has an effect or
# reads what it assigned, and a value computed from what it assigns, an
# interpolated String or a `?:` too, is read before it.
class T
  def initialize
    @s = "ab"
    @n = 1
    @f = 1.5
    @c = true
    @k = 0
  end

  def sm
    @k += 1
    "sm"
  end

  # what comes after the write reads it, and runs after it
  def local(s) = s.upcase.sub((s = "A"), s + "q") + s
  def ivar = sm.sub((@s = "m"), @s.upcase)
  def two_writes = sm.sub((@s = "new"), (@s += "q")) + @s
  def literal = "sm".sub((@s = "m"), (@s += "q")) + @s
  def a_local(t = "a") = "sm".sub((t = "m"), (t += "q")) + t
  def translate = "abcd".tr((@s = "ab"), (@s = "xy")).tr((@s = "x"), @s + "!") + @s
  def global = "say".gsub(($g = "a"), $g.succ) + $g
  def chained = "abcabc".sub("a") { |m| (@s = "Z") + m }.sub((@s = "b"), @s.upcase)
  def center = sm.center((@n = 8), (@s = "-")) + @s
  def prefix = @s.upcase.start_with?((@s = "A"), (@s += "q")).to_s + @s
  def suffix(t = "x") = "ab".end_with?("b", (t = "q")).to_s + t
  def in_place
    q = "z"
    hs = +"bb"
    hs.tr!((q = "b"), q.succ)
    hs + q
  end

  # what comes before the write reads the old value
  def interpolated = "#{@s}-" + (@s += "n")
  def appended = "#{@s}-" << (@s += "n")
  def compared = ("#{@s}" == (@s += "n")).to_s
  def receiver = "#{@s}-#{@n}".sub("a", (@s = "Q"))
  def argument = "x#{@s}y".sub("#{@s}", (@s = "Q")) + @s
  def in_parentheses = "xaby".sub((@s), (@s = "Q")) + @s
  def either = (@s || "k") + (@s += "w")
  def both = (@s && @s.upcase) + (@s += "n")
  def ternary = (@c ? @s.upcase : "z") + (@s += "n")
  def ternary_of_ints = ((@c ? @n + 1 : 0) - (@n += 5)).to_s
  def ternary_of_floats = ((@c ? @f * 2 : 0.0) - (@f += 5)).to_s
  def ternary_equal = ((@c ? @n + 1 : 0) == (@n += 1)).to_s
  def ternary_after = ((@n += 5) ^ (@c ? @n : 0)).to_s
  def plain = @s + (@s += "Q") + @s

  # one String, changed in place, is the same one on both sides
  def same_string
    @s = +"ab"
    (@s << "r") + (@s << "t") + "#{@s}|" + (@s << "z")
  end
end

puts T.new.local("ab")
puts T.new.a_local
%i[ivar two_writes literal translate global chained center prefix suffix in_place].each { |m| puts "#{m} #{T.new.send(m)}" }
%i[interpolated appended compared receiver argument in_parentheses either both].each { |m| puts "#{m} #{T.new.send(m)}" }
%i[ternary ternary_of_ints ternary_of_floats ternary_equal ternary_after plain same_string].each { |m| puts "#{m} #{T.new.send(m)}" }
