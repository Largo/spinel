# $_ belongs to the frame, also where only a proc or a block in it reads it.
require "stringio"

def shown
  pr = proc { |i| print; i }
  pr.call(1)
end
$_ = "main\n"
p shown

def set_and_shown
  $_ = "own\n"
  pr = proc { |i| print; i }
  pr.call(2)
end
p set_and_shown
print

# (a send by a computed name can reach gets, which sets $_)
class Stats
  attr_reader :max
  def initialize = @max = 1.5
  def count = 4
  def to_hash(*names)
    result = {}
    names.each { |m| result[m] = send(m) }
    result
  end
end
p Stats.new.to_hash("max", :count)

def read_in_block(io)
  seen = []
  2.times { seen << io.gets; seen << $_ }
  seen
end
p read_in_block(StringIO.new("a\nb\n"))
print
