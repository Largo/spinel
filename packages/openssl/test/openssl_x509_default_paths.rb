# OpenSSL::X509's DEFAULT_* constants (Discourse's subscriptions plugin
# hands DEFAULT_CERT_FILE to the Stripe client). The places differ between
# machines, so the test looks at their form only.
require "openssl"

puts OpenSSL::X509::DEFAULT_CERT_FILE_ENV, OpenSSL::X509::DEFAULT_CERT_DIR_ENV
puts OpenSSL::X509::DEFAULT_CERT_FILE.start_with?(OpenSSL::X509::DEFAULT_CERT_AREA)
puts OpenSSL::X509::DEFAULT_CERT_DIR.start_with?(OpenSSL::X509::DEFAULT_CERT_AREA)
puts OpenSSL::X509::DEFAULT_PRIVATE_DIR.start_with?(OpenSSL::X509::DEFAULT_CERT_AREA)
puts OpenSSL::X509::DEFAULT_CERT_FILE.frozen?
