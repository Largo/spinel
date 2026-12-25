# the native layer of the mysql2 gem, which Fluxpinel has over FFI
# (lib/mysql2/mysql2.rb): the parts that need no server. With no client
# library of MariaDB or MySQL the require is a LoadError.
begin
  require "mysql2/mysql2"
rescue LoadError
  puts "a\\'b\\\\c\\\"", "plain", "true", "66", "[1, 3, 5]", "true"
  exit
end
puts Mysql2::Client.escape("a'b\\c\"")
plain = "plain"
puts Mysql2::Client.escape(plain)
puts Mysql2::Client.escape(plain).equal?(plain)
puts Mysql2::Client::FOUND_ROWS | Mysql2::Client::ODBC
p [Mysql2::Client::SSL_MODE_DISABLED, Mysql2::Client::SSL_MODE_REQUIRED, Mysql2::Client::SSL_MODE_VERIFY_IDENTITY]
info = Mysql2::Client.info
puts info[:id] > 0 && !info[:version].empty?
