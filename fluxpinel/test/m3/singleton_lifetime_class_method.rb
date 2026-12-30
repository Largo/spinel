# A call of a class method on the singleton class of an object keeps neither of
# them: the object goes when nothing else has it (see singleton_lifetime.rb).

module Loud
  def shout = "#{text}!"
end

class Note
  attr_reader :text
  def initialize(text) = @text = text
  def self.label = "a note"
  def self.made(text) = new(text)
end

# (a Proc made beside the object would hold it)
$freed = 0
COUNT = proc { $freed += 1 }

def make(use)
  50.times do |i|
    o = Note.new("note #{i}")
    o.extend(Loud)
    use.call(o)
    ObjectSpace.define_finalizer(o, COUNT)
  end
  nil
end

def freed_of(&use)
  $freed = 0
  make(use)
  3.times do
    300.times { |i| Note.new("churn #{i}").extend(Loud).shout }
    GC.start
  end
  $freed >= 45
end

p freed_of { |o| o.shout }
p freed_of { |o| raise unless o.singleton_class.label == "a note" }
p freed_of { |o| raise if o.singleton_class.respond_to?(:nothing) }
p freed_of { |o| begin; o.singleton_class.nothing; rescue NoMethodError; end }
p freed_of { |o| def o.own = singleton_class.label; o.own }

# what has the class still has the object
k = Note.made("kept").extend(Loud).singleton_class
p k.label
300.times { |i| Note.new("churn #{i}").extend(Loud).singleton_class.label }
GC.start
p k.attached_object.shout, k.label
