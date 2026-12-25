# frozen_string_literal: true

# bootsnap/bootsnap of Fluxpinel
#
# The gem bootsnap requires its C extension on every Ruby but JRuby, yet its
# extconf.rb builds one for CRuby and TruffleRuby only. The extension caches
# CRuby's compiled instruction sequences, which Fluxpinel does not have, and
# the gem already leaves both of its caches off where RUBY_ENGINE is not one
# it knows. So this file stands in for the extension and defines nothing:
# `require "bootsnap/setup"` then loads and changes nothing.
