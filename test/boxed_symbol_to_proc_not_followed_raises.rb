# spinel: not-cruby -- CRuby has a to_proc for every Symbol
# to_proc of a boxed Symbol that came by a way the compiler does not follow
# raises NotImplementedError, where NoMethodError would say that a Symbol has
# no such method. Another receiver still has the NoMethodError.
row = [1, "x", nil]
other = row
other << :upcase
begin
  p row[3].to_proc.call("q")
rescue NotImplementedError => e
  puts e.message
end
begin
  p row[1].to_proc
rescue NoMethodError => e
  puts e.message
end

class Cart
  attr_reader :items
  def initialize = @items = [1]
  def last = @items[1]
end
cart = Cart.new
cart.items << :size
begin
  p cart.last.to_proc.call("abc")
rescue NoMethodError, NotImplementedError => e
  puts e.class
end
p cart.last
