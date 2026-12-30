# The path of a File call converts by the to_path of the program, and the keywords of the call are still there after it.
require "tmpdir"

class Place
  def initialize(path) = @path = path
  def to_path
    helper(1, k: 2)
    @path
  end
  def helper(a, k: 0) = [a, k]
end

Dir.mktmpdir do |d|
  file = File.join(d, "f")
  File.write(file, "one\ntwo\n")
  place = Place.new(file)
  File.foreach(place, "\n", encoding: "UTF-8") { |l| p [l, l.encoding.name] }
  File.foreach(place, chomp: true) { |l| p l }
  p File.foreach(place, chomp: true).to_a
  p File.read(place, encoding: "BINARY").encoding.name, File.readlines(place, chomp: true)
  p File.open(place, "r", encoding: "BINARY") { |f| f.read.encoding.name }
end
