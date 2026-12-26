# A file only an autoload loads, of a constant the program never names, does
# not keep the program from building with what the compiler refuses in it:
# CRuby loads no such file. Nor does what its load raises end the program. A
# Struct read ahead of the autoload that registers a constant of that name, or
# outside the module that gets it, is Ruby's own.
require_relative "autoload_unnamed/drops"

drops = Drops.new(3, 4)
p drops.total, Drops::Stats.new(1, 2).to_a
p Drops::Linux.listeners
Point = Struct.new(:x, :y)
p Point.new(1, 2).to_a
