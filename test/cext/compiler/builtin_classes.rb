require 'monitor'
require_relative 'builtin_classes'

p [String, Integer, Array, StandardError, Hash].map { |klass| BuiltinClasses.name_of(klass) }
p ["text".class, 1.class, [].class].map { |klass| BuiltinClasses.name_of(klass) }
p BuiltinClasses.instance?("text", String), BuiltinClasses.instance?(1, Integer), BuiltinClasses.instance?({}, Hash)
p BuiltinClasses.instance?(1.5, Float), BuiltinClasses.instance?(:a, Symbol), BuiltinClasses.instance?((1..2), Range)
p BuiltinClasses.instance?("text", Integer), BuiltinClasses.instance?(ArgumentError.new("x"), ArgumentError)
p BuiltinClasses.made

p BuiltinClasses.utf8?(Encoding::UTF_8), BuiltinClasses.utf8?("text".encoding), BuiltinClasses.utf8?(Encoding::BINARY)
p BuiltinClasses.binary?(Encoding::BINARY), BuiltinClasses.binary?("text".b.encoding), BuiltinClasses.binary?(Encoding::UTF_8)
p BuiltinClasses.utf8_text?("text"), BuiltinClasses.utf8_text?("text".b), BuiltinClasses.utf8?(Encoding.find("utf-8"))

p [Process, GC, ObjectSpace, Marshal, Signal, Math, Kernel, Comparable].map { |mod| BuiltinClasses.module?(mod) }
p BuiltinClasses.module?(String), BuiltinClasses.module?("text")

# A class known by its name alone, in a global across collections.
[Monitor.new, Mutex.new, Queue.new, SizedQueue.new(2), Random.new(1)].each do |object|
  BuiltinClasses.hold_class(object)
  GC.start
  GC.start
  300.times { |i| BuiltinClasses.pass(1e300 + i * 1e290) }
  p BuiltinClasses.held_class
end

p BuiltinClasses.globals
p [[1].each, (1..3).each_slice(2), [1], nil].map { |object| BuiltinClasses.enumerator?(object) }
p BuiltinClasses.status
