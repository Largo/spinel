# spinel: int64
# Date, DateTime and BigDecimal are written in C in CRuby: their instances
# have no instance variables but those the program gives them, whatever
# names the classes that stand for them here use. A name reads, writes and
# is asked for as on any object, and the value itself stays what it was.
require "date"
require "bigdecimal"
require "stringio"
require "strscan"

class Point
  attr_reader :x
  def initialize(x) = @x = x
end

def show(o)
  case o
  when Date then "#{o.class} #{o}"
  else o.class.to_s
  end
end

d = Date.new(2020, 1, 2)
p d.instance_variables, d.instance_variable_get(:@jd), d.instance_variable_defined?(:@jd)
dt = DateTime.new(2021, 2, 3, 4, 5, 6)
p dt.instance_variables, dt.instance_variable_get(:@hour), dt.instance_variable_defined?(:@day)
p dt.hour, dt.min, dt.sec, dt.sec_fraction, dt.minute, dt.second
b = BigDecimal("1.5")
p b.instance_variables, b.instance_variable_get(:@digits)

list = [d, dt, StringIO.new("text"), StringScanner.new("scan"), Point.new(7), Object.new]
names = %w[@jd @year @hour @day_fraction @string @x @other]
names.each do |n|
  list.each do |o|
    before = [o.instance_variable_defined?(n), o.instance_variable_get(n)]
    r = o.instance_variable_set(n, "v#{n}")
    p [o.class, n, before, r, o.instance_variable_get(n), o.instance_variable_defined?(n)]
  end
end
list.each { |o| p [show(o), o.instance_variables] }
p d, d.jd, d.year, d + 1, (d + 1).instance_variables, d == Date.new(2020, 1, 2)
p dt, dt.hour, dt.to_date, dt.to_time.utc.year
p list[2].read, list[3].scan(/\w+/), list[4].x

# removed by a computed name, and by one it does not have
n = names[0]
p d.remove_instance_variable(n), d.instance_variables
begin
  d.remove_instance_variable(n)
rescue NameError => e
  p e.class, e.message
end
begin
  dt.remove_instance_variable(["@year"].first)
  dt.remove_instance_variable(["@month"].first)
rescue NameError => e
  p e.message
end

# a frozen one refuses the write
f = Date.new(1999, 12, 31).freeze
begin
  f.instance_variable_set(n, 1)
rescue => e
  puts "#{e.class}: #{e.message}"
end
p f.instance_variables, f.day

# a copy takes the program's names along
c = d.dup
p c.instance_variables == d.instance_variables, c.instance_variable_get("@day_fraction"), c
c.instance_variable_set("@only_copy", 1)
p d.instance_variable_defined?("@only_copy")

# dumped and loaded, the value is the same
p Marshal.load(Marshal.dump(Date.new(2001, 2, 3))), Marshal.load(Marshal.dump(DateTime.new(2001, 2, 3, 4, 5, 6)))
p Marshal.load(Marshal.dump(BigDecimal("12.25"))) == b * 2 + BigDecimal("9.25")
