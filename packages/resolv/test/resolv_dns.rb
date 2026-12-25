# Resolv::DNS against a name server of the test: MX, addresses, a CNAME, a
# reply that is cut off (TCP), a name that does not exist, the search list
require "socket"
require "resolv"

def labels(name)
  name.split(".").map { |l| [l.bytesize].pack("C") + l }.join.b + "\0".b
end

def record(type, data)
  # the name of the record points back to the question
  [0xc00c, type, 1, 300, data.bytesize].pack("nnnNn") + data
end

def answers(name, type)
  case [name, type]
  when ["example.test", 15] then [record(15, [20].pack("n") + labels("mx2.example.test")), record(15, [10].pack("n") + "\3mx1\xC0\x0C".b)]
  when ["example.test", 1] then [record(1, [192, 0, 2, 7].pack("C4")), record(1, [192, 0, 2, 8].pack("C4"))]
  when ["example.test", 28] then [record(28, [0x2001, 0xdb8, 0, 0, 0, 0, 0, 1].pack("n8"))]
  when ["www.example.test", 1]
    [record(5, labels("example.test")), labels("example.test") + [1, 1, 300, 4, 192, 0, 2, 7].pack("nnNnC4")]
  when ["example.test", 16] then [record(16, "\5hello\6 world".b)]
  when ["example.test", 6] then [record(6, labels("ns.example.test") + labels("root.example.test") + [1, 2, 3, 4, 5].pack("N5"))]
  when ["_sip._tcp.example.test", 33] then [record(33, [1, 2, 5060].pack("n3") + labels("sip.example.test"))]
  when ["big.example.test", 16] then Array.new(12) { |i| record(16, [200].pack("C") + ("a".ord + i).chr.b * 200) }
  when ["7.2.0.192.in-addr.arpa", 12] then [record(12, labels("host.example.test"))]
  when ["empty.example.test", 15] then []
  when ["loop.example.test", 15] then [record(15, [1].pack("n") + "\xC0\x2B".b)]
  end
end

def reply(query, tcp)
  at = 12
  name = []
  while (size = query.getbyte(at)) != 0
    name << query.byteslice(at + 1, size)
    at += size + 1
  end
  type = query.byteslice(at + 1, 2).unpack1("n")
  question = query.byteslice(12, at + 5 - 12)
  id = query.unpack1("n")
  list = answers(name.join("."), type)
  return [id, 0x8183, 1, 0, 0, 0].pack("n6") + question if list.nil?
  return [id, 0x8380, 1, 0, 0, 0].pack("n6") + question if !tcp && list.sum(&:bytesize) > 480
  [id, 0x8180, 1, list.size, 0, 0].pack("n6") + question + list.join
end

udp = UDPSocket.new
udp.bind("127.0.0.1", 0)
port = udp.addr[1]
tcp = TCPServer.new("127.0.0.1", port)
Thread.new do
  loop do
    query, from = udp.recvfrom(512)
    # a reply with another number comes first, and is not taken
    udp.send(reply([query.unpack1("n") ^ 1].pack("n") + query.byteslice(2, 510), false), 0, from[3], from[1])
    udp.send(reply(query, false), 0, from[3], from[1])
  end
end
Thread.new do
  loop do
    sock = tcp.accept
    size = sock.read(2).unpack1("n")
    out = reply(sock.read(size), true)
    sock.write([out.bytesize].pack("n") + out)
    sock.close
  end
end

IN = Resolv::DNS::Resource::IN
config = { nameserver_port: [["127.0.0.1", port]], search: ["example.test"], ndots: 1 }
Resolv::DNS.open(config) do |dns|
  dns.timeouts = 2
  dns.getresources("example.test", IN::MX).each { |mx| puts "#{mx.preference} #{mx.exchange} #{mx.ttl}" }
  puts dns.getresources("example.test", IN::A).map { |a| a.address.to_s }.inspect
  puts dns.getresources("example.test", IN::AAAA).map { |a| a.address.to_s }.inspect
  puts dns.getresources("www.example.test", IN::A).map { |a| a.address.to_s }.inspect
  puts dns.getresource("example.test", IN::TXT).strings.inspect
  puts dns.getresource("example.test", IN::TXT).data
  soa = dns.getresource("example.test", IN::SOA)
  puts "#{soa.mname} #{soa.rname} #{soa.serial} #{soa.refresh} #{soa.retry} #{soa.expire} #{soa.minimum}"
  srv = dns.getresource("_sip._tcp.example.test", IN::SRV)
  puts "#{srv.priority} #{srv.weight} #{srv.port} #{srv.target}"
  puts dns.getresources("big.example.test", IN::TXT).map { |t| t.data[0] + t.data.size.to_s }.join(" ")
  puts dns.getname("192.0.2.7").to_s
  puts dns.getresources("empty.example.test", IN::MX).size
  puts dns.getresources("nowhere.test", IN::MX).size
  puts dns.getresources("loop.example.test", IN::MX).size
  # the search list completes a short name
  puts dns.getresources("www", IN::A).map { |a| a.address.to_s }.inspect
  puts dns.getaddress("example.test").to_s
  begin
    dns.getaddress("nowhere.test")
  rescue Resolv::ResolvError => e
    puts e.message
  end
  begin
    dns.getresource("nowhere.test", IN::MX)
  rescue Resolv::ResolvError => e
    puts e.message
  end
end

puts Resolv.new([Resolv::DNS.new(config)]).getaddresses("example.test").first(2).inspect
puts Resolv.new([Resolv::DNS.new(config)]).getname("192.0.2.7")

# nobody answers: an empty answer after the wait, or the error that was asked for
quiet = UDPSocket.new
quiet.bind("127.0.0.1", 0)
Resolv::DNS.open(nameserver_port: [["127.0.0.1", quiet.addr[1]]], search: []) do |dns|
  dns.timeouts = 0.05
  puts dns.getresources("example.test", IN::MX).size
end
Resolv::DNS.open(nameserver_port: [["127.0.0.1", quiet.addr[1]]], search: [], raise_timeout_errors: true) do |dns|
  dns.timeouts = [0.05, 0.05]
  begin
    dns.getresources("example.test", IN::MX)
  rescue Resolv::ResolvError => e
    puts "#{e.class} #{e.message}"
  end
  begin
    dns.timeouts = -1
  rescue ArgumentError => e
    puts e.message
  end
end
