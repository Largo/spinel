# What RubyGems asks of a Ruby engine: it requires rubygems/defaults/ENGINE
# when it loads. Fluxpinel brings no RubyGems; a program that loads the one
# of a Ruby installation (with --disable-gems) gets these answers.
require "fluxpinel/builtin_gems"

# (rbconfig.rb of CRuby has this constant, and Bundler reads it)
CROSS_COMPILING = nil unless defined?(CROSS_COMPILING)

# The program loads rubygems.rb with `load`. It is a loaded feature from then
# on, as in CRuby: a gem that requires "rubygems" does not run it again.
file = $LOAD_PATH.map { |dir| File.join(File.expand_path(dir), "rubygems.rb") }.find { |path| File.file?(path) }
$LOADED_FEATURES << file if file && !$LOADED_FEATURES.include?(file)

module Gem
  # The default gems are the packages of spinel, one file for each.
  def self.default_specifications_dir = File.expand_path("../spinel/default", __dir__)

  # A gem is not built for Fluxpinel: a C extension has a stand-in in its lib
  # directory or a package of spinel, or its require says what is missing.
  # So no gem is set aside for a build that did not happen. Bundler asks
  # the stub for its extensions; the full specification keeps them, as the
  # file of a gem that is installed is written from it.
  class Specification
    prepend(Module.new { def missing_extensions? = false })
  end
  class StubSpecification
    prepend(Module.new do
      def missing_extensions? = false
      def extensions = []
    end)
  end

  # A gem that spinel has as a package activates and adds no directory.
  module SpinelPackages
    def full_require_paths
      Fluxpinel::BUILTIN_GEMS.include?(name) ? [] : super
    end
  end
  Specification.prepend SpinelPackages
  StubSpecification.prepend SpinelPackages
end
