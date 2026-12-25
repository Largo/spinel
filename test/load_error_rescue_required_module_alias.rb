# `require of the native file; NAME = Native; rescue LoadError; require of the
# other; NAME = Pure`: the required files are there and their mixins' hooks run
# nothing else, so NAME is Native, and the other file is no part of the program.
require_relative "load_error_rescue_required_module_alias/main"

p Hashes::V32, Hashes::V32.str_hash("ab"), Hashes::V32.native_hash("ab")
V32 = Hashes::V32
p V32.str_hash("abc")

class Bloom
  include Hashes::V32
  def slot(key) = native_hash(key) % 7
end
p Bloom.new.slot("abc")
p defined?(Hashes::Pure32)
