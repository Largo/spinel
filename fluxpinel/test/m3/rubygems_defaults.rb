# What RubyGems gets from Fluxpinel when it loads (rubygems/defaults/spinel),
# over the two classes that the file adds to.
module Gem
  module BasicSpec
    attr_reader :name
    def initialize(name) = @name = name
    def full_require_paths = ["/gems/#{name}/lib"]
    def missing_extensions? = true
    def extensions = ["ext/extconf.rb"]
  end
  class Specification; include BasicSpec; end
  class StubSpecification; include BasicSpec; end
end
require "rubygems/defaults/spinel"

p CROSS_COMPILING
puts Gem.default_specifications_dir.end_with?("/lib/rubygems/spinel/default")
p File.directory?(Gem.default_specifications_dir)
[Gem::Specification, Gem::StubSpecification].each do |c|
  # a gem of the program, and one that spinel has as a package
  %w[rack bigdecimal].each { |n| s = c.new(n); p [c, n, s.full_require_paths, s.missing_extensions?, s.extensions] }
end
