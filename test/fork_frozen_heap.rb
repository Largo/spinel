# A large heap is frozen before a fork (sp_gc_fork_freezes): full collections
# pass over it in both processes. What is stored into it afterwards, and what
# it still names, has to live on through them.

class Node
  attr_accessor :name, :link, :table
  def initialize(name, link, table)
    @name = name
    @link = link
    @table = table
  end
end

N = 120_000
KEEP = Array.new(N) { |i| Node.new("name #{i} " * 8, [i.to_s, "s#{i}"], { "k#{i}" => "v#{i}" }) }
WORDS = {}
2000.times { |i| WORDS["word #{i}"] = "text #{i}" }
BIG = Array.new(5000) { |i| "big #{i}" }          # too large for a slab slot
TEXT = Array.new(500) { |i| +"text #{i} " * 20 }

def churn(tag)
  2.times do |r|
    N.times do |i|
      n = KEEP[i]
      case i % 40
      when 0 then n.link = ["#{tag} #{r}", i.to_s]
      when 1 then n.table["#{tag}#{r}"] = "new #{i}"
      when 2 then n.link << "#{tag} #{r}"
      when 3 then n.name << "#{tag}"
      when 4 then n.table.delete("k#{i}")
      end
    end
    BIG[r * 100] = "#{tag} big #{r}"
    WORDS["#{tag} #{r}"] = "w#{r}"
    TEXT.each { |t| 30.times { t << "more of it" } }
    GC.start
    junk = Array.new(50_000) { |i| [i.to_s, "junk #{i}"] }
    raise "junk" unless junk[777] == ["777", "junk 777"]
  end
end

def sum
  a = 0
  KEEP.each_with_index do |n, i|
    a += n.name.size + n.link.size + n.table.size
    a += 1 if n.name.start_with?("name #{i} ")
    a += 1 if n.table["k#{i}"] == "v#{i}"
    a += n.link.last.size
  end
  WORDS.each { |k, v| a += k.size + v.size }
  BIG.each { |b| a += b.size }
  TEXT.each_with_index { |t, i| a += t.size if t.start_with?("text #{i} ") && t.end_with?("more of it", " ") }
  a
end

def in_child(name)
  r, w = IO.pipe
  pid = fork do
    r.close
    w.write(yield)
    w.close
    exit!(true)
  end
  w.close
  text = r.read
  Process.wait(pid)
  puts "#{name}: #{text} #{$?.success?}"
end

puts "before: #{sum}"
in_child("reads") { GC.start; GC.start; sum.to_s }
in_child("writes") { churn("a"); sum.to_s }
churn("parent")
puts "parent: #{sum}"
in_child("second") { churn("b"); sum.to_s }
in_child("grandchild") do
  churn("c")
  r, w = IO.pipe
  pid = fork { churn("d"); w.write(sum.to_s); w.close; exit!(true) }
  w.close
  Process.wait(pid)
  "#{r.read} #{sum}"
end
# most of the frozen objects dropped: a later collection frees them
in_child("drops") { KEEP.clear; churn_free = 5.times.map { GC.start; Array.new(1000) { |i| i.to_s }.size }; "#{churn_free.sum} #{KEEP.size}" }
puts "after: #{sum}"
