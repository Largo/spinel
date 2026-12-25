# respond_to? of an OpenStruct: a member has a writer
require "ostruct"
o = OpenStruct.new(a: 1)
p o.respond_to?(:a=), o.respond_to?(:b=), o.respond_to?("a="), o.respond_to?(:a, true), o.respond_to?(:a=, true)
o.freeze
p o.respond_to?(:a=)
