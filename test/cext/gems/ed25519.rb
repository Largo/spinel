# gem: ed25519 1.4.0
require "ed25519"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
def hex(s) = s.unpack1("H*")
def bin(s) = [s].pack("H*")

try("version") { [Ed25519::VERSION, Ed25519::KEY_SIZE, Ed25519::SIGNATURE_SIZE, Ed25519.provider] }
try("self_test") { Ed25519.self_test }

# RFC 8032, 7.1
[["9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", ""],
 ["4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb", "72"],
 ["c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7", "af82"]].each do |seed, message|
  try("rfc 8032 #{message.size / 2}") do
    key = Ed25519::SigningKey.new(bin(seed))
    signature = key.sign(bin(message))
    [hex(key.verify_key.to_bytes), hex(signature), key.verify_key.verify(signature, bin(message))]
  end
end

KEY = Ed25519::SigningKey.new("A" * 32)
try("key") { [hex(KEY.seed), hex(KEY.keypair), KEY.keypair.bytesize, KEY.keypair.encoding, KEY.to_bytes == KEY.seed, KEY.to_str] }
try("verify key") { v = KEY.verify_key; [v.class, v.inspect, hex(v.to_bytes), v.to_str == v.to_bytes] }
[0, 1, 63, 64, 111, 112, 127, 128, 129, 1000, 70_000].each do |n|
  try("message of #{n}") { m = "m" * n; s = KEY.sign(m); [hex(s)[0, 40], s.bytesize, s.encoding, KEY.verify_key.verify(s, m)] }
end
try("utf8 message") { s = KEY.sign("gr\u00fc\u00dfe"); [hex(s), KEY.verify_key.verify(s, "gr\u00fc\u00dfe".b)] }
try("nul message") { KEY.sign("a\0b") == KEY.sign("a") }
SIGNATURE = KEY.sign("message")
try("deterministic") { KEY.sign("message") == SIGNATURE }
try("another message") { KEY.verify_key.verify(SIGNATURE, "massage") }
try("another key") { Ed25519::SigningKey.new("B" * 32).verify_key.verify(SIGNATURE, "message") }
try("a flipped bit") { s = SIGNATURE.dup; s.setbyte(10, s.getbyte(10) ^ 1); KEY.verify_key.verify(s, "message") }
try("a high S") { KEY.verify_key.verify(SIGNATURE[0, 63] + "\xff".b, "message") }
try("a short signature") { KEY.verify_key.verify("x" * 63, "message") }
try("an empty signature") { KEY.verify_key.verify("", "message") }

try("short seed") { Ed25519::SigningKey.new("A" * 31) }
try("long seed") { Ed25519::SigningKey.new("A" * 33) }
try("nil seed") { Ed25519::SigningKey.new(nil) }
try("number as a key") { Ed25519::VerifyKey.new(42) }
try("short verify key") { Ed25519::VerifyKey.new("abc") }
try("validate") { Ed25519.validate_key_bytes("k" * 32) }
try("from_keypair") { k = Ed25519::SigningKey.from_keypair(KEY.keypair); [k.seed == KEY.seed, k.sign("m") == KEY.sign("m")] }
try("corrupt keypair") { Ed25519::SigningKey.from_keypair("A" * 64) }
try("short keypair") { Ed25519::SigningKey.from_keypair("A" * 32) }
try("keypair of nil") { Ed25519::SigningKey.from_keypair(nil) }
try("generate") do
  a = Ed25519::SigningKey.generate
  b = Ed25519::SigningKey.generate
  s = a.sign("hello")
  again = Ed25519::VerifyKey.new(a.verify_key.to_bytes)
  [a.seed.bytesize, a.seed == b.seed, again.verify(s, "hello"), (b.verify_key.verify(s, "hello") rescue $!.message)]
end

ref = Ed25519::Provider::Ref10
try("provider keypair") { hex(ref.create_keypair("s" * 32)) }
try("provider seed size") { ref.create_keypair("s") }
try("provider seed type") { ref.create_keypair(nil) }
try("provider sign size") { ref.sign("k", "m") }
try("provider sign type") { ref.sign("k" * 64, 1) }
try("provider verify") { [ref.verify(KEY.verify_key.to_bytes, SIGNATURE, "message"), ref.verify(KEY.verify_key.to_bytes, SIGNATURE, "other")] }
try("provider verify key size") { ref.verify("k", SIGNATURE, "message") }
try("provider verify signature size") { ref.verify("k" * 32, "s", "message") }
try("errors") { [Ed25519::VerifyError, Ed25519::VerifyError.superclass, Ed25519::SelfTestFailure.superclass] }
