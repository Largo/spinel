# RSA#to_pem, #export, #to_s, #public_to_pem and #public_to_der, and the way
# back through RSA.new
require "openssl"

key = OpenSSL::PKey::RSA.new(1024)
pem = key.to_pem
lines = pem.lines
puts lines.first, lines.last
p lines[1..-2].map(&:size).uniq.first, pem == key.export, pem == key.to_s
back = OpenSSL::PKey::RSA.new(pem)
p back.private?, back.n == key.n, back.to_der == key.to_der

pub = key.public_key
ppem = pub.to_pem
puts ppem.lines.first, ppem.lines.last
p ppem == key.public_to_pem, pub.to_der == key.public_to_der
again = OpenSSL::PKey::RSA.new(ppem)
p again.private?, again.n == key.n
sig = key.sign("SHA256", "data")
p again.verify("SHA256", sig, "data"), again.verify("SHA256", sig, "other")
