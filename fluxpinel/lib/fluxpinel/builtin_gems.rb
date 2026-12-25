# The gems with a C part that spinel has as a package of its own: the files
# of an installed gem of that name stay off $LOAD_PATH, so a require finds
# the package.
module Fluxpinel
  BUILTIN_GEMS = %w[
    bigdecimal cgi date digest erb etc fcntl ffi fiddle io-console json nokogiri openssl pathname
    prism psych pty racc sqlite3 stringio strscan syslog zlib
  ].freeze
end
