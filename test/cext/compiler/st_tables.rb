require_relative "st_tables"
p StTables.numbers
p StTables.iterating
p StTables.strings
p StTables.dropped_twice
p StTables.own_type
p StTables.cases("abc", "ABC", 3), StTables.cases("abd", "ABC", 2), StTables.cases("ab", "ABC", 3), StTables.cases("", "", 0), StTables.cases("b", "A", 1)
