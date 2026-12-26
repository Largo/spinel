require 'json'
require_relative 'late_unused'

# The program does not name the method that defines others: it is as if there were none.
p LateUnused.early
p JSON.parse('{"a": [1, null]}'), 1.respond_to?(:late_label)
begin
  5.late_label
rescue NoMethodError => e
  puts e.message
end
