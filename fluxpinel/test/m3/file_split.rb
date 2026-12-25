# File.split: the dirname and the basename of a path (zeitwerk walks up with it)
p File.split("/a/b/c.rb"), File.split("x"), File.split("/"), File.split("a/b/"), File.split("")
p File.split("/home//user///file.txt"), File.split("./rel"), File.split("../up/")
require "pathname"
p File.split(Pathname.new("/p/q"))
dir, base = File.split(__FILE__)
p base, dir == File.dirname(__FILE__)
begin
  File.split(nil)
rescue TypeError => e
  puts e.message
end
