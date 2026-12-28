# Array#join converts its separator only where there is something to join, and a receiver without join is the
# NoMethodError whatever the separator is.
def glue(x, s) = x.join(s)
def try(x, s)
  p glue(x, s)
rescue TypeError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
[",", nil, :s, 3].each do |s|
  try([], s)
  try([1, "b"], s)
  try([:a], s)
  try(5, s)
  try({ a: 1 }, s)
end
