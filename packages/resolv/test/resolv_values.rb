# Resolv::IPv4, Resolv::IPv6 and Resolv::DNS::Name
require "resolv"

%w[192.0.2.1 0.0.0.0 255.255.255.255].each { |s| puts Resolv::IPv4.create(s).to_s, Resolv::IPv4.create(s).to_name.to_s }
%w[::1 :: 2001:db8::1 2001:DB8:0:0:1:0:0:1 fe80::1:2 1:2:3:4:5:6:7:8 1:0:3:0:5:0:7:0 ::ffff:1.2.3.4 1::].each do |s|
  address = Resolv::IPv6.create(s)
  puts address.to_s
end
puts Resolv::IPv6.create("2001:db8::1").to_name.to_s
puts Resolv::IPv4.create("1.2.3.4") == Resolv::IPv4.create("1.2.3.4")
puts Resolv::IPv6.create("::1") == Resolv::IPv6.create("0::1")
["1.2.3", "1.2.3.400"].each do |s|
  Resolv::IPv4.create(s)
rescue ArgumentError => e
  puts e.message
end

name = Resolv::DNS::Name.create("www.Example.test")
puts name.to_s, name.absolute?, name.length
full = Resolv::DNS::Name.create("www.example.test.")
puts full.to_s, full.absolute?, full.inspect
puts full == Resolv::DNS::Name.create("WWW.example.TEST."), full == name
puts full.subdomain_of?(Resolv::DNS::Name.create("example.test."))
puts Resolv::DNS::Name.create("example.test.").subdomain_of?(full)
puts name.hash == Resolv::DNS::Name.create("www.example.test").hash
