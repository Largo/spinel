# A required file that raises is run again by the next require, so its
# constants are assigned twice. The second table is a new one: its elements
# are those of the code, not what the first run's stores left, and the first
# run's Arrays, which $seen still holds, are apart from it.
$seen = []
$ready = false
$loaded = false
begin
  require_relative "baked_tables_again/rows"
rescue => e
  puts "first: #{e.message}"
end
p $loaded, FLAT, GROWN, ROWS, Rows::SHIFTS
FLAT.push(1, 2, 3, 4, 5, 6)
$ready = true
require_relative "baked_tables_again/rows"
p $loaded, FLAT, GROWN, ROWS, Rows::SHIFTS
p $seen.size
p $seen[0], $seen[3]
p $seen[0].equal?($seen[3]), $seen[1].equal?($seen[4]), $seen[2].equal?($seen[5])
$seen[2][0] << 99
p ROWS
p require_relative("baked_tables_again/rows")
