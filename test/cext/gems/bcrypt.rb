# gem: bcrypt 3.1.22
require "bcrypt"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
Engine = BCrypt::Engine
Password = BCrypt::Password

# the vectors of the gem's own specs
[["", "$2a$06$DCq7YPn5Rq63x1Lad4cll.", "$2a$06$DCq7YPn5Rq63x1Lad4cll.TV4S6ytwfsfvkgY8jIucDrjc8deX1s."],
 ["a", "$2a$06$m0CrhHm10qJ3lXRY.5zDGO", "$2a$06$m0CrhHm10qJ3lXRY.5zDGO3rS2KdeeWLuGmsfGlMfOxih58VYVfxe"],
 ["abc", "$2a$06$If6bvum7DFjUnE9p2uDeDu", "$2a$06$If6bvum7DFjUnE9p2uDeDu0YHzrHM6tf.iqN8.yx.jNN1ILEf7h0i"],
 ["abcdefghijklmnopqrstuvwxyz", "$2a$06$.rCVZVOThsIa97pEDOxvGu", "$2a$06$.rCVZVOThsIa97pEDOxvGuRRgzG64bvtJ0938xuqzv18d3ZpQhstC"],
 ["~!@#$%^&*()      ~!@#$%^&*()PNBFRD", "$2a$06$fPIsBO8qRqkjj273rfaOI.", "$2a$06$fPIsBO8qRqkjj273rfaOI.HtSV9jLDpTbZn782DC6/t7qT67P6FfO"]].each do |secret, salt, expected|
  try("vector #{secret.size}") { h = Engine.hash_secret(secret, salt); [h, h == expected, h.encoding] }
end
SALT = "$2a$04$abcdefghijklmnopqrstuu"
%w[$2a$ $2b$ $2x$ $2y$ $2c$].each { |v| try("version #{v}") { Engine.hash_secret("secret \u00fc\xff", "#{v}04$abcdefghijklmnopqrstuu") } }
[1, 55, 56, 71, 72, 73, 255, 256, 1000].each { |n| try("secret of #{n}") { Engine.hash_secret("x" * n, SALT) } }
try("truncation") { Engine.hash_secret("y" * 72, SALT) == Engine.hash_secret("y" * 100, SALT) }
try("utf8 truncation") { Engine.hash_secret("\u00fc" * 40, SALT) == Engine.hash_secret("\u00fc" * 36, SALT) }
try("nil secret") { Engine.hash_secret(nil, SALT) }
try("symbol secret") { Engine.hash_secret(:secret, SALT) == Engine.hash_secret("secret", SALT) }
try("number secret") { Engine.hash_secret(1234, SALT) == Engine.hash_secret("1234", SALT) }
try("nul in the secret") { Engine.hash_secret("a\0b", SALT) }
try("binary secret") { Engine.hash_secret("\xff\xfe\x01".b, SALT) }
try("bad cost") { Engine.hash_secret("a", "$2a$99$abcdefghijklmnopqrstuu") }
try("low cost") { Engine.hash_secret("a", "$2a$03$abcdefghijklmnopqrstuu") }
["", "nino", "$2a$04$abc", "$2a$04$" + "?" * 22].each { |salt| try("invalid salt #{salt}") { Engine.hash_secret("a", salt) } }
try("nil salt") { Engine.hash_secret("a", nil) }
try("valid_salt?") { [SALT, "", "$2a$4$x"].map { |s| Engine.valid_salt?(s) } }
try("valid_secret?") { ["a", nil, 1].map { |s| Engine.valid_secret?(s) } }
try("private") { Engine.__bc_crypt("a", SALT) }
try("private salt") { Engine.__bc_salt("$2a$", 4, "0123456789abcdef") }

try("salt") { s = Engine.generate_salt(5); [s.size, s[0, 7], Engine.valid_salt?(s), s.encoding, s == Engine.generate_salt(5)] }
[1, 4, 10, 31].each { |c| try("salt cost #{c}") { Engine.generate_salt(c)[0, 7] } }
try("salt cost 40") { Engine.generate_salt(40) }
try("salt cost 0") { Engine.generate_salt(0) }
try("salt cost -1") { Engine.generate_salt(-1) }
try("salt cost string") { Engine.generate_salt("6")[0, 7] }
try("salt cost nil") { Engine.generate_salt(nil) }
try("autodetect") { Engine.autodetect_cost("$2a$08$c1") }
try("calibrate") { Engine.calibrate(0) }
try("default cost") { Engine.cost }
Engine.cost = 5
try("set cost") { [Engine.cost, Password.create("x").cost] }
Engine.cost = nil
try("reset cost") { [Engine.cost, Engine::MIN_COST, Engine::MAX_COST, Engine::MAX_SECRET_BYTESIZE] }

try("create") { pw = Password.create("secret", cost: 4); [pw.size, pw.version, pw.cost, pw.salt.size, pw.checksum.size, pw.class, pw.to_s.class] }
try("compare") { pw = Password.create("s3cr3t", cost: 4); [pw == "s3cr3t", pw == "wrong", pw != "s3cr3t", pw.is_password?("s3cr3t"), pw == pw, pw == ""] }
try("too expensive") { Password.create("x", cost: 32) }
stored = Password.new("$2a$06$If6bvum7DFjUnE9p2uDeDu0YHzrHM6tf.iqN8.yx.jNN1ILEf7h0i")
try("stored") { [stored, stored.version, stored.cost, stored.salt, stored.checksum, stored == "abc", stored == "abd", stored.to_s == stored] }
try("stored is a String") { [stored.is_a?(String), stored.length, stored[0, 4], stored + "!", "#{stored}"] }
try("split") { Password.new("$2y$04$abcdefghijklmnopqrstuu" + "x" * 31).then { |pw| [pw.version, pw.cost, pw.salt, pw.checksum] } }
["", "nonsense", "$2a$06$short", "$2a$06$If6bvum7DFjUnE9p2uDeDu0YHzrHM6tf.iqN8.yx.jNN1ILEf7h0i\n"].each { |h| try("invalid hash #{h.size}") { Password.new(h) } }
try("valid_hash?") { [stored.to_s, "x"].map { |h| Password.valid_hash?(h) } }
try("tampered") { pw = Password.new("$2a$06$If6bvum7DFjUnE9p2uDeDu0YHzrHM6tf.iqN8.yx.jNN1ILEf7h0j"); pw == "abc" }
class Account
  attr_reader :password_hash
  def password = (@password ||= Password.new(@password_hash))
  def password=(plain)
    @password = Password.create(plain, cost: 4)
    @password_hash = @password.to_s
  end
end
try("account") do
  a = Account.new
  a.password = "open sesame"
  b = a.dup
  [a.password == "open sesame", b.password == "Open Sesame", a.password_hash == b.password_hash]
end
try("errors") { [BCrypt::Errors::InvalidSalt, BCrypt::Errors::InvalidCost, BCrypt::Errors::InvalidSecret].map { |e| [e, e.superclass, e.ancestors.include?(StandardError)] } }
try("threads") { Array.new(3) { |i| Thread.new { Engine.hash_secret("t#{i}", SALT) } }.map(&:value) }
