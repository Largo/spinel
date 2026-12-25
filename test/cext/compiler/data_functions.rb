require_relative 'data_functions'

a = DataItem.new(1, ["a"])
b = DataItem.new(2, ["b"])
p a.functions, b.functions
p a.other.functions, b.functions, a.number
p b.keep.functions, a.functions, b.number
p a.replace(10), a.number, a.held
p b.replace(20), b.number, b.held

# Many objects, of which every third takes the other function, every third none
def make(from)
  300.times do |i|
    item = DataItem.new(i, "held #{i}" * 3)
    case i % 3
    when 0 then item.other
    when 1 then item.keep
    end
    raise "wrong #{i}" unless item.number == i && item.held == "held #{i}" * 3
  end
  nil
end
make(0)
kept = (0...50).map { |i| DataItem.new(i, ["kept #{i}"]).other.own }
GC.start
make(1)
GC.start
freed, other, marked = DataItem.counts
p freed > 0, other > 0, freed <= 200, other <= 200, marked
p kept.map(&:held).flatten.uniq.size, kept.sum(&:number), kept.last.functions
p a.held, b.held, a.forget.held, a.functions

def try(value)
  %i[number_of item_of point_of other_of].map do |name|
    DataItem.public_send(name, value)
  rescue TypeError => e
    e.message
  end
end
[nil, true, 1, 1.5, "text", :sym, [], Object.new, DataPoint].each { |value| p try(value) }
p try(a).drop(2), try(DataPoint.new).drop(2)
