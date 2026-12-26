# A library that loads its extension, or else its pure Ruby stand-in: the
# extension is there, so what Spinel does not compile in the stand-in (or in a
# file it alone loads) does not stop the build.
require_relative "load_error_fallback/library"

p Library::Engine, Library::Engine.new.run
