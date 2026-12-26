# ...and beside classes of the program with a flush of their own.
class Lines
  def initialize = @lines = []
  def <<(line) = (@lines << line; self)
  def flush = @lines.size.tap { @lines.clear }
end
class Tee
  def flush = $stdout
end

lines = Lines.new << "a" << "b"
[$stdout, lines, Tee.new].each do |out|
  answer = out.flush
  p answer.equal?($stdout), answer == 2
end
