# gem: bcrypt_pbkdf 1.1.2
require "bcrypt_pbkdf"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
def hex(s) = s && s.unpack1("H*")

[["password", "salt", 32, 4], ["password", "\0", 16, 4], ["\0", "salt", 16, 4], ["password", "salt", 56, 8], ["password\0", "salt", 40, 4], ["pass\0wor", "sa\0l", 16, 4]].each do |pass, salt, len, rounds|
  try("key #{pass.inspect} #{salt.inspect} #{len} #{rounds}") { k = BCryptPbkdf.key(pass, salt, len, rounds); [hex(k), k.bytesize, k.encoding] }
end
[1, 2, 31, 32, 33, 63, 64, 65, 100, 1000, 1024].each { |n| try("length #{n}") { k = BCryptPbkdf.key("secret", "0123456789abcdef", n, 1); [k.bytesize, hex(k)[0, 32]] } }
try("length 1025") { BCryptPbkdf.key("secret", "salt", 1025, 1) }
try("length 0") { BCryptPbkdf.key("secret", "salt", 0, 1) }
try("rounds 0") { BCryptPbkdf.key("secret", "salt", 32, 0) }
try("no password") { BCryptPbkdf.key("", "salt", 32, 1) }
try("no salt") { BCryptPbkdf.key("secret", "", 32, 1) }
try("utf8") { hex(BCryptPbkdf.key("gr\u00fc\u00dfe", "\u65e5\u672c", 16, 2)) }
try("binary") { hex(BCryptPbkdf.key("\xff\xfe".b, "\x80\x81".b, 16, 2)) }
try("a long password") { hex(BCryptPbkdf.key("p" * 5000, "s" * 5000, 16, 2)) }
try("deterministic") { BCryptPbkdf.key("a", "b", 48, 3) == BCryptPbkdf.key("a", "b", 48, 3) }
try("float length") { BCryptPbkdf.key("a", "b", 8.9, 1).bytesize }
try("string length") { BCryptPbkdf.key("a", "b", "8", 1) }
try("nil rounds") { BCryptPbkdf.key("a", "b", 8, nil) }
try("arity") { BCryptPbkdf::Engine.__bc_crypt_pbkdf("a", "b", 8) }
try("hash") { hex(BCryptPbkdf::Engine.__bc_crypt_hash("p" * 64, "s" * 64)) }
try("hash of zeros") { h = BCryptPbkdf::Engine.__bc_crypt_hash("\0" * 64, "\0" * 64); [hex(h), h.encoding] }
try("hash of short input") { [BCryptPbkdf::Engine.__bc_crypt_hash("p" * 63, "s" * 64), BCryptPbkdf::Engine.__bc_crypt_hash("p" * 64, "s")] }
try("engine") { [BCryptPbkdf.class, BCryptPbkdf::Engine.class, BCryptPbkdf::Engine.superclass, BCryptPbkdf::Engine.respond_to?(:__bc_crypt_hash)] }
