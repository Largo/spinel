# An alias, and the def of the same name in a file that methods load and the program loads after them: the alias has the
# body in effect where it stands.
require_relative "alias_before_deferred_load_lib/first"
p [Loaded.x, Loaded.y, Loaded.z]
Loaded.setup
p [Loaded.x, Loaded.y, Loaded.z]
require_relative "alias_before_deferred_load_lib/redefines"
p [Loaded.x, Loaded.y, Loaded.z]
k = Made.new
p [k.v, k.w]
k.load
p [k.v, k.w]
