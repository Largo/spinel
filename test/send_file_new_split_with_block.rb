# A send of a run-time name with the caller's `&b` to a class that takes
# `new` and `split`: File.new leaves the block unused and answers the File,
# File.split counts its own arguments, not String#split's
require "tmpdir"
class Forward
  def initialize(r) = @r = r
  def call(m, *a, &b) = @r.__send__(m, *a, &b)
end
path = File.join(Dir.tmpdir, "spinel_send_file_new_split_#{Process.pid}.txt")
File.write(path, "hi\n")
p Forward.new(File).call(ARGV[0] || :split, "/a/b")
p Forward.new("a b").call(ARGV[0] || :split, " ")
f = Forward.new(File).call(ARGV[0] || :new, path)
p f.gets
f.close
p Forward.new(IO).call(ARGV[0] || :read, path)
File.delete(path)
