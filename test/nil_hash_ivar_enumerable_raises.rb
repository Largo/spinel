# An Enumerable method called on an ivar that holds a Hash or an Array at
# other times and nil now raises nil's NoMethodError, with a block or without
# one; to_a and to_h are methods of nil's own, and `&.` answers nil.
class C
  def initialize
    @h = { x: 1, y: 2 }
    @a = [1, 2]
    if ARGV.empty?
      @h = nil
      @a = nil
    end
  end
  def fill
    @h = { x: 1, y: 2 }
    @a = [1, 2]
  end
  def h1 = @h.each_slice(2).to_a
  def h2 = @h.each_slice(2) { }
  def h3 = @h.each_cons(2).to_a
  def h4 = @h.min_by { |k, v| v }
  def h5 = @h.sort_by { |k, v| -v }
  def h6 = @h.partition { |k, v| v > 1 }
  def h7 = @h.reduce { |a, b| a }
  def h8 = @h.zip([1, 2])
  def h9 = @h.first(1)
  def h10 = @h.each_with_index.to_a
  def h11 = @h.inject(0) { |s, (k, v)| s + v }
  def h12 = @h.to_set.size
  def h13 = @h.sum { |k, v| v }
  def h14 = @h.group_by { |k, v| v }
  def h15 = @h.to_a
  def h16 = @h.to_h
  def h17 = @h.to_h { |k, v| [v, k] }
  def a1 = @a.slice_when { |a, b| b > a }.to_a
  def a2 = @a.chunk_while { |a, b| b > a }.to_a
  def a3 = @a.to_h { |v| [v, 1] }
  def a4 = @a.each_slice(1).to_a
  def a5 = @a.to_a
  def s1 = @h&.to_h { |k, v| [v, k] }
  def s2 = @a&.to_h { |v| [v, 1] }
  def s3 = [@h&.to_h, @h&.to_a, @h&.each_slice(2) { }, @h&.min_by { |k, v| v }]
end

def try(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{name}: #{e.message.start_with?("undefined method")}"
end

c = C.new
2.times do
  try("each_slice") { c.h1 }
  try("each_slice block") { c.h2.class }
  try("each_cons") { c.h3 }
  try("min_by") { c.h4 }
  try("sort_by") { c.h5 }
  try("partition") { c.h6 }
  try("reduce") { c.h7 }
  try("zip") { c.h8 }
  try("first") { c.h9 }
  try("each_with_index") { c.h10 }
  try("inject") { c.h11 }
  try("to_set") { c.h12 }
  try("sum") { c.h13 }
  try("group_by") { c.h14 }
  try("to_a") { c.h15 }
  try("to_h") { c.h16 }
  try("to_h block") { c.h17 }
  try("slice_when") { c.a1 }
  try("chunk_while") { c.a2 }
  try("array to_h block") { c.a3 }
  try("array each_slice") { c.a4 }
  try("array to_a") { c.a5 }
  try("&. to_h block") { c.s1 }
  try("&. array to_h block") { c.s2 }
  try("&. others") { c.s3 }
  c.fill
end
n = C.new
begin
  n.h1
rescue NoMethodError => e
  puts e.message
end
begin
  n.h2
rescue NoMethodError => e
  puts e.message
end
