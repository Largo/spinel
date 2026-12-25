# Socket.ip_address_list and BasicSocket.do_not_reverse_lookup, which Puma
# reads before it binds
require "socket"
list = Socket.ip_address_list
p list.all?(Addrinfo)
p list.select(&:ipv4_loopback?).map(&:ip_address)
p BasicSocket.do_not_reverse_lookup
p(BasicSocket.do_not_reverse_lookup = false)
p Socket.do_not_reverse_lookup
p TCPSocket.do_not_reverse_lookup
BasicSocket.do_not_reverse_lookup = true
p BasicSocket.do_not_reverse_lookup
