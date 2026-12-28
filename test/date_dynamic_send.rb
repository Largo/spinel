# A send of a computed name in a program that loads date, whose Date and DateTime both answer hour and min: the
# replaced version of a reader that no call keeps has no function
require "date"

def ask(value, name, *args) = value.__send__(name, *args)

p ask({a: 1}, :fetch, :a)
p Date.new(2024, 1, 2)
p DateTime.new(2024, 1, 2, 3, 4).min
