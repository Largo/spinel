require_relative 'late_nested'

module LateNested
  class Item
    def own = "own"
  end
end
class Below < LateNested::Item
end

def attempt(label)
  puts "#{label}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{label}: #{e.class} #{e.message.lines.first.chomp}"
end

def ask(item)
  attempt('label') { item.label }
  attempt('hidden') { item.hidden }
  attempt('shown') { item.shown }
  attempt('each_two') { item.each_two.to_a }
  attempt('block') { item.each_two { |n| puts n } }
end

ask(LateNested::Item.new)
attempt('made') { LateNested::Item.made(1)[0] }
attempt('deep') { LateNested::Outer::Deep.made(1)[0] }
p LateNested.setup
ask(LateNested::Item.new)
ask(Below.new)
attempt('made') { LateNested::Item.made(1)[1].own }
attempt('deep') { LateNested::Outer::Deep.made(:x)[1].label }
p LateNested::Item.new.each_two.with_index.to_a
