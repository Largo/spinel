# to_proc of a boxed Symbol raises NoMethodError where the program undefines it
class Symbol
  undef_method :to_proc
end
row = [1, "x"]
other = row
other << :upcase
begin
  p row[2].to_proc
rescue NoMethodError => e
  puts e.message
end
p row[2].to_s
