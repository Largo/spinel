# the native layer of the trilogy gem, which Fluxpinel has in Ruby
# (lib/trilogy/cext.rb): the constants, with no gem and no server
require "trilogy/cext"
p Trilogy::QUERY_FLAGS_DEFAULT, Trilogy::QUERY_FLAGS_CAST_BOOLEANS | Trilogy::QUERY_FLAGS_FLATTEN_ROWS
p Trilogy::SERVER_STATUS_IN_TRANS, Trilogy::SERVER_STATUS_MORE_RESULTS_EXISTS
p Trilogy::SSL_DISABLED, Trilogy::SSL_PREFERRED_NOVERIFY, Trilogy::TLS_VERSION_13
p Trilogy::CHARSET_UTF8MB4_GENERAL_CI, Trilogy::CHARSET_BINARY, Trilogy::CHARSET_UTF8MB4_0900_AI_CI
p Trilogy.constants.grep(/\ACHARSET_/).size
p Trilogy.private_instance_methods(false).sort.first(4)
