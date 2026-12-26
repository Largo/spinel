# const_later_alias_beside_class.rb, where the library whose method loads the
# other class is required ahead of the module's own file.
require_relative "const_later_alias_ahead_of_class_lib/quick"
require_relative "const_later_alias_ahead_of_class_lib/codec"

p Codec.read("a", 1), Codec::Reader.new("b", 2).read, Codec.state, Codec::State.make
Fast.take_over
p Codec.read("a", 1), Codec::Reader.new("b").read, Codec.state, Codec::State.make
p Codec::Reader, Codec::State
