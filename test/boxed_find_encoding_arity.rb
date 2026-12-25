# Encoding is a value of the program, so `x.find { }` on a boxed x has an arm
# for Encoding.find, which takes one argument.
def try_find(x)
  x.find { |c| c.to_s.size > 1 }
rescue ArgumentError => e
  e.message
end

class Rows
  def initialize(rows) = @rows = rows
  def find(id = nil)
    return @rows.detect { |r| yield r } if block_given?
    @rows[id]
  end
end

ENCS = [Encoding, "a"]
p Encoding.find("utf-8")
[Encoding, [1, 22], Rows.new(["c", "dd"]), { "k" => 1 }].each { |x| p try_find(x) }

def try_two(x) = x.find("a", "b")
begin
  [Encoding].each { |x| try_two(x) }
rescue ArgumentError => e
  p e.message
end
