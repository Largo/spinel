# Array#join of a boxed receiver converts a boxed separator as a typed one's
# does: a String, an object's to_str or nil, and TypeError for any other value.
class Comma
  def to_str = ", "
end

def join(list, separator) = list.join(separator)
def try(list, separator)
  p join(list, separator)
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end

lists = [[1, "2", :three], [4, 5], %w[a b], [1.5, [2, [3]]]]
["-", nil, Comma.new, 5, 1.5, :sym, [], false].each do |separator|
  lists.each { |list| try(list, separator) }
end
