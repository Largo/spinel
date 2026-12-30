# respond_to? of names that only some of the builtin classes have: an Integer, a String or an object of the program has
# no sum, floor, ...
names = %i[sum floor ceil round min max first last each map keys values push shift compact flatten uniq abs succ upcase size length
           include? key? fetch dig join reverse empty? to_a to_h to_f to_i begin end step call arity]
class Plain; end
[5, 2.5, "s", :s, nil, true, [1], { a: 1 }, 1..2, Plain.new, Plain, proc { }, 3r, 2i].each do |v|
  puts "#{v.class}: #{names.select { |n| v.respond_to?(n) }.join(" ")}"
end
