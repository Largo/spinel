# spinel: gc-stress
# The String pattern of gsub and sub with a block can be one that nothing else
# holds: it lives until the block has had it, though the call allocates.
class Name < String; end
class Key
  def initialize(text) = @text = text
  def to_str = @text + ""
end

def fresh(text) = text + ""
def boxed(i) = [1, fresh("b"), Key.new("b"), /c/][i]

TEXT = "abcbdbeb"
p TEXT.gsub(fresh("b")) { |m| m + "." }
p TEXT.sub(fresh("b")) { |m| m + "." }
p TEXT.gsub(boxed(1)) { |m| m + "." }
p TEXT.sub(boxed(1)) { |m| m + "." }
p TEXT.gsub(boxed(2)) { |m| m + "." }
p TEXT.sub(boxed(2)) { |m| m + "." }
p TEXT.gsub(boxed(3)) { |m| m + "." }
p TEXT.gsub(fresh("b")) { |*m| m[0] + "." }
p TEXT.gsub(boxed(1)) { |*m| m.inspect }
p TEXT.gsub(Name.new("b")) { |m| m + "." }

# the block keeps the pattern
seen = []
p TEXT.gsub(fresh("b")) { |m| seen << m; m + "!" }
p TEXT.gsub(boxed(1)) { |m| seen << m; m + "!" }
p TEXT.gsub(boxed(2)) { |m| seen << m; "-" * 3 }
p seen

copy = TEXT.dup
p copy.gsub!(fresh("b")) { |m| m + "." }, copy
copy = TEXT.dup
p copy.gsub!(boxed(1)) { |m| m + "." }, copy
copy = TEXT.dup
p copy.sub!(boxed(2)) { |m| m + "." }, copy
