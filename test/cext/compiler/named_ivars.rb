# frozen_string_literal: true
require_relative 'named_ivars'
require 'date'
require 'stringio'

class Plain
  attr_accessor :a
end
class Table
  attr_reader :rows, :size
  def initialize
    @size = 3
    @rows = [1]
  end
  def total = @size + @rows.sum
end
class SubTable < Table
  attr_accessor :b
end
Rec = Struct.new(:size)

def try
  yield
rescue => e
  "#{e.class}: #{e.message.sub(/: #<.*/, '')}"
end

objects = [Plain.new, Table.new, SubTable.new, Rec.new(4), Object.new, Date.new(2020, 1, 2), DateTime.new(2020, 1, 2, 3, 4, 5),
           StringIO.new(+'text'), [1, 2], {}, RuntimeError.new('r'), CextNamed::Box.new('own'), CextNamed]
objects.each do |o|
  p [o.class, CextNamed.rows(o), CextNamed.size(o), CextNamed.set?(o, '@rows'), CextNamed.get(o, '@jd')]
  CextNamed.set_rows(o, %w[r])
  CextNamed.set(o, '@jd', :jd)
  CextNamed.set_size(o, 2)
  CextNamed.set(o, '@rows', CextNamed.rows(o) + %w[s])
  p [CextNamed.rows(o), CextNamed.size(o), CextNamed.get(o, '@jd'), CextNamed.get(o, '@size'), CextNamed.get(o, '@none')]
  p [CextNamed.set?(o, '@rows'), CextNamed.set?(o, '@size'), CextNamed.set?(o, '@none'), CextNamed.set?(o, '@jd')]
  p o.instance_variables.sort, o.instance_variable_get(:@rows), o.instance_variable_defined?(:@size)
end
plain, table, sub, rec, _, date, stamp, io, _, _, _, box = objects
p plain.instance_variables, plain.a, plain.dup.instance_variables, CextNamed.rows(plain.dup)
p table.rows, table.size, try { table.total }, sub.rows, sub.b, sub.instance_variables
p rec.size, rec, rec.instance_variables
p date, date.jd, stamp.hour, io.read, box.rows
p plain.inspect.sub(/0x\h+/, 'XX')
s = Marshal.dump(plain)
l = Marshal.load(s)
p s, l.instance_variables, CextNamed.rows(l), CextNamed.get(l, '@jd')
p plain.remove_instance_variable(:@rows), CextNamed.rows(plain), CextNamed.set?(plain, '@rows'), plain.instance_variables.sort

# an object with a singleton method, and a block run with the object as self
class Row
  attr_reader :id
  def initialize(id) = @id = id
  def go(&b) = instance_exec(5, &b)
end
before = Row.new(1)
CextNamed.set_rows(before, 'R')
CextNamed.set_size(before, 2)
def before.r = @rows
after = Row.new(2)
def after.r = 5
CextNamed.set_rows(after, 'S')
CextNamed.set_size(after, 3)
plainest = Object.new
def plainest.hi = @rows
CextNamed.set_rows(plainest, 'T')
CextNamed.set_size(plainest, 4)
pair = Rec.new(1)
def pair.zz = 1
CextNamed.set_rows(pair, 'U')
[before, after, plainest, pair].each { |o| p [CextNamed.rows(o), CextNamed.size(o), o.instance_variables, o.instance_variable_get(:@rows)] }
p before.r, after.r, plainest.hi, pair.size
p after.instance_eval { "#{@id}: #{@rows.inspect} #{@size}" }, before.go { |z| [z, @rows, @size] }
chain = nil
500.times do |i|
  link = Row.new(i)
  CextNamed.set_rows(link, chain)
  chain = link
end
GC.start
n = 0
while chain
  n += chain.id
  chain = CextNamed.rows(chain)
end
p n

frozen = [Plain.new.freeze, Table.new.freeze, Date.new(2020, 1, 2).freeze, [1].freeze, 'lit', 1, :sym, nil]
frozen.each do |o|
  p [try { CextNamed.set_rows(o, 1) }, try { CextNamed.set(o, '@named', 1) }, CextNamed.rows(o), CextNamed.get(o, '@named')]
end
kept = Plain.new
CextNamed.set_rows(kept, Array.new(3) { |i| "row #{i}" })
CextNamed.set(kept, '@late', 'x' * 40)
GC.start
junk = Array.new(2000) { |i| "x#{i}" * 9 }
GC.start
p CextNamed.rows(kept), CextNamed.get(kept, '@late'), junk.size
