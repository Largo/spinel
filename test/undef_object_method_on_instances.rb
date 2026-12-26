# A class that undefines a public method of Object (msgpack's Buffer: undef_method :dup): a call of it on an
# instance raises NoMethodError, whatever the builtin would have answered.
class Weird
  attr_reader :x
  def initialize(x) = @x = x
  undef_method :dup
  undef_method :clone, :freeze
  undef hash
  undef :object_id, to_s
end
class Child < Weird; end
class Own < Weird
  def dup = Own.new(x + 1)
  def to_s = "own #{x}"
end
class Plain
  attr_accessor :y
end
class Ghost
  undef_method :dup
  def method_missing(name, *args) = [:missing, name, args]
  def respond_to_missing?(*) = true
end
def try
  p yield
rescue NoMethodError => e
  puts "#{e.message} (#{e.name.inspect})"
end

w = Weird.new(1)
try { w.dup }
try { w.clone }
try { w.clone(freeze: false) }
try { w.freeze }
try { w.hash }
try { w.object_id }
try { w.to_s }
try { w.x }
try { Child.new(2).dup }
try { Own.new(2).dup.x }
try { Own.new(2).to_s }
try { Plain.new.dup.y }

boxed = [w, Child.new(3), Own.new(4), Plain.new, "text", 5, nil, [1]]
boxed.each do |v|
  try { v.dup.class }
  try { v.freeze.class }
end
try { boxed[0].clone(freeze: true) }
try { boxed[3].frozen? }

def copies(list)
  n = 0
  list.each do |v|
    begin
      n += 1 if v&.dup
    rescue NoMethodError
      n += 100
    end
  end
  n
end
p copies(boxed)
def maybe(v) = v || Weird.new(9)
try { maybe(nil).dup }
try { (maybe(nil) if boxed.empty?)&.dup }
try { boxed.empty? ? w.dup : 7 }
try { boxed.empty? && w.dup }
p w.respond_to?(:dup), Own.new(1).respond_to?(:dup), boxed[1].respond_to?(:clone)

# a call ahead of the undef runs the builtin's method
class Later
  def initialize = @a = 1
end
l = Later.new
p l.dup.class
class Later
  undef_method :dup
end
try { l.dup }
