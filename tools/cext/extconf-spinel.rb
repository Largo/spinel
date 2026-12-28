# Loaded by the host CRuby ahead of a gem's extconf.rb (tools/cext-extconf.rb):
# mkmf tests for functions, types and headers against Spinel's C API and its
# runtime, not the host's, so an extension takes the way it has for a Ruby
# that lacks one. The compiler and all else mkmf asks for stay the host's.
require 'rbconfig'

library = ENV.fetch('SPINEL_CEXT_LIBRARY')
[RbConfig::CONFIG, RbConfig::MAKEFILE_CONFIG].each do |config|
  config['rubyhdrdir'] = config['rubyarchhdrdir'] = ENV.fetch('SPINEL_CEXT_INCLUDE')
  # one name for both: mkmf then leaves the library out of the Makefile
  config['LIBRUBY'] = config['LIBRUBY_A'] = library
  config['LIBRUBYARG'] = config['LIBRUBYARG_SHARED'] = config['LIBRUBYARG_STATIC'] = library
  config['CPPFLAGS'] = "#{config['CPPFLAGS']} #{ENV.fetch('SPINEL_CEXT_DEFINES')}"
end
require 'mkmf'

MakeMakefile.prepend(Module.new do
  # A macro of Spinel's headers counts as the function CRuby has: without
  # HAVE_RB_X the extension would define one of that name itself.
  def try_func(func, libs, headers = nil, opt = '', &block)
    super || (func.to_s.match?(/\A(?:rb|ruby|st|onig)_\w+\z/) && macro_defined?(func, cpp_include(headers), opt))
  end
end)
