# A builtin's class method given a splat of the run's length and a block:
# the method's own `&b`, handed on whether or not there is one, or a block
# written at the call. The list went to C whole, as the path.
require "tmpdir"
PATH = File.join(Dir.tmpdir, "spinel_class_method_splat_with_block_#{Process.pid}.txt")
File.write(PATH, "hi\nyo\n")

def base(*a, &b) = File.basename(*a, &b)
def read(*a, &b) = File.read(*a, &b)
def esc(*a, &b) = Regexp.escape(*a, &b)
def join(*a, &b) = File.join(*a, &b)
def sqrt(*a, &b) = Integer.sqrt(*a, &b)
def open_it(*a, &b) = File.open(*a, &b)
def lines(*a, &b) = File.foreach(*a, &b)
p base("/a/b.txt", ".txt"), base("/a/b.txt") { 1 }
p read(PATH), read(PATH, 3), esc("a.b"), join("a", "b"), sqrt(17), sqrt(26) { 1 }
open_it(PATH) { |f| p f.read }
io = open_it(PATH, "r")
p io.gets
io.close
lines(PATH) { |l| p l }
begin
  open_it
rescue ArgumentError
  puts "open: ArgumentError"
end

# through a name the run gives
class Forward
  def initialize(r) = @r = r
  def call(m, *a, &b) = @r.__send__(m, *a, &b)
end
p Forward.new(File).call(ARGV[0] || :read, PATH)
p Forward.new(File).call(ARGV[0] || :basename, "/a/b.rb", ".rb")
p Forward.new(File).call(ARGV[0] || :open, PATH) { |f| f.gets }
p Forward.new([3, 1]).call(ARGV[0] || :first)

# a block written at the call
def first_line(*a) = File.open(*a) { |f| f.gets }
def upcased(*a) = File.open(*a) { |f| return f.read.upcase }
def count(*a)
  n = 0
  File.foreach(*a) do |l|
    [1, 2].each { |x| n += x }
    add = ->(k) { k + n }
    n = add.(1)
    break n if l == "none\n"
  end
  n
end
p first_line(PATH), first_line(PATH, "r"), upcased(PATH), count(PATH), count(PATH, "h")

# File.foreach is IO's, with no block
def each_line_of(*a) = File.foreach(*a)
p each_line_of(PATH).to_a

# File.split has its own count, not String#split's; File.new leaves a block
# unused (CRuby warns so) and answers the File
def split(*a, &b) = File.split(*a, &b)
def made(*a, &b) = File.new(*a, &b)
def made_one(a, &b) = File.new(a, &b)
p split("/a/b"), split("/a/b") { 1 }
p made(PATH).gets, made(PATH, "r").gets, made_one(PATH) { 1 }.gets, File.new(PATH) { 1 }.gets
class Pair
  def self.new(*a) = a.size
end
p Pair.new(1, 2)
File.delete(PATH)
