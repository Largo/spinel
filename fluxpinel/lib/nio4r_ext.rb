# nio4r in Ruby, for Fluxpinel, which does not load the nio4r_ext
# extension of the nio4r gem. The gem has a selector over IO.select for
# the platforms with no extension (NIO4R_PURE): these are its files.
# lib/nio.rb then names the engine "libev"; the classes are the Ruby ones.
require "nio/monitor"
require "nio/selector"
require "nio/bytebuffer"
