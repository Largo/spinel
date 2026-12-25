# A method of a builtin class called with a splat (`File.basename(*a)`)
# takes the arguments it holds also where a class of the program has a
# method or a reader of the same name, which a class value does not find:
# the Array itself was passed, and the C did not compile. The same by a
# name known at run time.
class Path
  attr_reader :escape
  def initialize(s) = @escape = s
  def basename(x) = "B#{x}"
  def exist?(a, b, c) = [a, b, c]
end
args = ["/x.y/z"] * (ARGV.size + 1)
p File.basename(*args)
p File.basename(*args, ".rb")
p File.exist?(*args)
p Regexp.escape(*args)
p Path.new("q").basename(*args)
two = ["/x/a.rb", ".rb"]
two.push(".rb") if ARGV.size > 3
p File.basename(*two)
begin
  two << "more"
  File.basename(*two)
rescue ArgumentError => e
  p e.class
end
recvs = [Regexp, File, File, Path.new("q"), Path.new("r")]
%w[escape basename exist? basename escape].each_with_index do |n, i|
  given = n == "escape" && i > 0 ? [] : ["/x.y/z"]
  p recvs[i].public_send(n.to_sym, *given)
end
