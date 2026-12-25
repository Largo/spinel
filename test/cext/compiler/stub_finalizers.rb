require_relative 'stub_roots'

# a method's entry runs the finalizers that are due, before the call has a frame
class OtherRoots
  def same(a) = [a]
end
def owner(i) = i < 0 ? OtherRoots.new : StubRoots.new

$runs = 0
$kept = nil
class Finalized
  def initialize = ObjectSpace.define_finalizer(self, Finalized.last)
  def self.last = proc { $runs += 1; $kept = Array.new(30) { |k| ["last #{k}"] } }
end

wrong = []
120.times do |i|
  Finalized.new
  got = owner(i).same("text #{i}")
  wrong << got unless got == "text #{i}"
  got = owner(i).same(3..i)
  wrong << got unless got == (3..i)
end
p wrong.size, wrong.first
