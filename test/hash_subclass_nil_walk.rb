# A walk that goes through the pairs of a Hash raises on a nil in its place,
# for an ivar that holds an object of a Hash subclass as for a Hash, and a
# method the program gives nil answers there.
class Table < Hash; end
class Holder
  def fill = (@h = Table.new; @h[1] = 2; self)
  def clear = (@h = nil; self)
  def slices = @h.each_slice(1).to_a
  def slices_block = @h.each_slice(1) { |x| p x }
  def conses = @h.each_cons(1).to_a
  def zipped = @h.zip([1])
  def sorted = @h.sort
  def entry = @h.each_entry { |x| p x }
  def whiles = @h.chunk_while { |a, b| true }.to_a
  def pairs = @h.to_a
end
def report(name)
  p yield
rescue NoMethodError
  puts "#{name}: NoMethodError"
end
[Holder.new.clear, Holder.new.fill].each do |o|
  report(:each_slice) { o.slices }
  report(:each_slice_block) { o.slices_block }
  report(:each_cons) { o.conses }
  report(:zip) { o.zipped }
  report(:sort) { o.sorted }
  report(:each_entry) { o.entry }
  report(:chunk_while) { o.whiles }
  report(:to_a) { o.pairs }
end
