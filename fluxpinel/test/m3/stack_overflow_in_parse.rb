# The first call of a def, and an eval, parse a text, and the stack can run out there. What the parser had then is gone:
# its memory, and the names that it added.
deep = "#{'[' * 900}#{']' * 900}"
def r(n) = ($d = n; n == $stop ? at_the_end : r(n + 1))
def overflow
  $stop = nil
  r(0)
rescue SystemStackError
end
# at_the_end is called with room for that many calls of r
def with_room(calls)
  3.times { overflow }
  $stop = $d - calls
  x = begin; r(0); rescue SystemStackError; :cut; end
  overflow   # (writes over what were the frames of the parser)
  x
end
rooms = [0, 5, 10, 20, 40, 60, 90, 120, 200]

rooms.each_with_index do |n, i|
  eval "def at_the_end; #{deep} if false; :end; end"
  x = with_room(n)
  binding.local_variable_set(:a, 1)
  raise "?" unless [:end, :cut].include?(x)
end
p at_the_end

# many new names: the table of the names grows in the parse
def at_the_end = eval($text)
rooms.each_with_index do |n, i|
  names = Array.new(3000) { |j| "name_#{i}_#{j}" }
  $text = text = "#{names.map { |x| "#{x} = 1" }.join("; ")}; #{deep}; [#{names.last}, :cut_#{i}]"
  x = with_room(n)
  b = binding
  b.local_variable_set(:"new_#{i}", i)
  raise "?" unless x == :cut || x == [1, :"cut_#{i}"]
  p b.local_variable_get(:"new_#{i}"), eval("name_#{i}_7 = 5; other_#{i} = 6; [name_#{i}_7, other_#{i}, local_variables.include?(:name_#{i}_7)]")
  p eval(text), eval("def q#{i}(name_#{i}_9:, zork_#{i}: 2) = [name_#{i}_9, zork_#{i}]; q#{i}(name_#{i}_9: 1)")
end
p method(:q3).parameters
