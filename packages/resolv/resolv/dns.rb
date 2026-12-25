# Resolv::DNS -- the resolver of the resolv package that asks the name
# servers itself: the records of a name (MX, TXT, SRV and the others),
# addresses and names, over UDP, and over TCP for a reply that is cut off.
#
# The order of the questions is CRuby's: the candidates of the search list,
# and for each the name servers in turn, with a longer wait in each round.
#
# Absent: LOC, WKS, SVCB and HTTPS records (a reply that has one answers it
# as a Resource::Generic with its bytes), zone transfers, Resolv::MDNS and
# the server side (Resolv::DNS::Message is for the use of this file).
require "timeout"

class Resolv
  class ResolvTimeout < Timeout::Error
  end

  class IPv4
    Regex256 = /0|1(?:[0-9][0-9]?)?|2(?:[0-4][0-9]?|5[0-5]?|[6-9])?|[3-9][0-9]?/
    Regex = IPV4_REGEX

    def self.create(arg)
      return arg if arg.is_a?(IPv4)
      raise ArgumentError, "cannot interpret as IPv4 address: #{arg.inspect}" unless IPV4_REGEX.match?(arg.to_s)
      new(arg.to_s.split(".").map(&:to_i).pack("C4"))
    end

    attr_reader :address

    def initialize(address)
      raise ArgumentError, "IPv4 address must be 4 bytes" unless address.bytesize == 4
      @address = address
    end

    def to_s = @address.unpack("C4").join(".")

    def inspect = "#<Resolv::IPv4 #{self}>"

    # The name that answers the names of the address
    def to_name = DNS::Name.create(@address.unpack("C4").reverse.join(".") + ".in-addr.arpa.")

    def ==(other) = other.is_a?(IPv4) && @address == other.address

    def eql?(other) = self == other

    def hash = @address.hash
  end

  class IPv6
    Regex = IPV6_REGEX

    def self.create(arg)
      return arg if arg.is_a?(IPv6)
      text = arg.to_s
      raise ArgumentError, "not numeric IPv6 address: #{text}" unless IPV6_REGEX.match?(text)
      text = text.sub(/%.*/, "")
      if (dot = text.index(/\d+\.\d+\.\d+\.\d+\z/))
        four = text[dot..].split(".").map(&:to_i)
        text = text[0, dot] + format("%x:%x", four[0] << 8 | four[1], four[2] << 8 | four[3])
      end
      head, tail = text.split("::", 2)
      front = head.to_s.split(":").map { |part| part.to_i(16) }
      back = tail.to_s.split(":").map { |part| part.to_i(16) }
      gap = text.include?("::") ? 8 - front.size - back.size : 0
      new((front + [0] * gap + back).pack("n8"))
    end

    attr_reader :address

    def initialize(address)
      raise ArgumentError, "IPv6 address must be 16 bytes" unless address.bytesize == 16
      @address = address
    end

    # The longest run of zeros is "::", the first one of two that are as long
    def to_s
      parts = @address.unpack("n8")
      best = 0
      size = 0
      at = 0
      while at < 8
        run = 0
        run += 1 while at + run < 8 && parts[at + run] == 0
        if run > size
          best = at
          size = run
        end
        at += run > 0 ? run : 1
      end
      return parts.map { |part| part.to_s(16) }.join(":") if size < 2
      front = parts[0, best].map { |part| part.to_s(16) }.join(":")
      back = parts[(best + size)..].map { |part| part.to_s(16) }.join(":")
      "#{front}::#{back}"
    end

    def inspect = "#<Resolv::IPv6 #{self}>"

    def to_name = DNS::Name.create(@address.unpack1("H32").reverse.chars.join(".") + ".ip6.arpa.")

    def ==(other) = other.is_a?(IPv6) && @address == other.address

    def eql?(other) = self == other

    def hash = @address.hash
  end

  class DNS
    Port = 53
    UDPSize = 512

    class DecodeError < StandardError
    end

    class EncodeError < StandardError
    end

    # A domain name: its labels, and whether it ends in a dot
    class Name
      def self.create(arg)
        return arg if arg.is_a?(Name)
        raise ArgumentError, "cannot interpret as DNS name: #{arg.inspect}" unless arg.is_a?(String)
        new(arg.split(".").reject(&:empty?), arg.end_with?("."))
      end

      attr_reader :labels

      def initialize(labels, absolute = true)
        @labels = labels
        @absolute = absolute
      end

      def absolute? = @absolute

      def length = @labels.length

      def [](index) = @labels[index]

      def to_a = @labels

      def to_s = @labels.join(".")

      def inspect = "#<Resolv::DNS::Name: #{self}#{@absolute ? "." : ""}>"

      def ==(other) = other.is_a?(Name) && key == other.key && @absolute == other.absolute?

      def eql?(other) = self == other

      def hash = key.hash

      # The labels with no difference of case
      def key = @labels.map(&:downcase)

      def subdomain_of?(other)
        raise ArgumentError, "not a domain name: #{other.inspect}" unless other.is_a?(Name)
        return false unless @absolute == other.absolute?
        size = other.length
        return false if length <= size
        key[-size, size] == other.key
      end
    end

    # A record of a reply. Each kind has its number as TypeValue.
    class Resource
      attr_accessor :ttl

      ClassValue = nil
      TypeValue = nil

      def ==(other) = self.class == other.class && values == other.values

      def eql?(other) = self == other

      def hash = values.hash

      # The fields of the record
      def values = []

      # A record of a kind that has no class here: its bytes
      class Generic < Resource
        attr_reader :data, :type_value

        def initialize(data, type_value = 0)
          @data = data
          @type_value = type_value
        end

        def values = [@type_value, @data]
      end

      class ANY < Resource
        TypeValue = 255
      end

      # A record that is one name
      class DomainName < Resource
        attr_reader :name

        def initialize(name) = @name = name

        def values = [@name]
      end

      class NS < DomainName
        TypeValue = 2
      end

      class CNAME < DomainName
        TypeValue = 5
      end

      class PTR < DomainName
        TypeValue = 12
      end

      class SOA < Resource
        TypeValue = 6

        attr_reader :mname, :rname, :serial, :refresh, :retry, :expire, :minimum

        def initialize(mname, rname, serial, refresh, retry_, expire, minimum)
          @mname = mname
          @rname = rname
          @serial = serial
          @refresh = refresh
          @retry = retry_
          @expire = expire
          @minimum = minimum
        end

        def values = [@mname, @rname, @serial, @refresh, @retry, @expire, @minimum]
      end

      class HINFO < Resource
        TypeValue = 13

        attr_reader :cpu, :os

        def initialize(cpu, os)
          @cpu = cpu
          @os = os
        end

        def values = [@cpu, @os]
      end

      class MINFO < Resource
        TypeValue = 14

        attr_reader :rmailbx, :emailbx

        def initialize(rmailbx, emailbx)
          @rmailbx = rmailbx
          @emailbx = emailbx
        end

        def values = [@rmailbx, @emailbx]
      end

      class MX < Resource
        TypeValue = 15

        attr_reader :preference, :exchange

        def initialize(preference, exchange)
          @preference = preference
          @exchange = exchange
        end

        def values = [@preference, @exchange]
      end

      class TXT < Resource
        TypeValue = 16

        attr_reader :strings

        def initialize(first, *rest) = @strings = [first, *rest]

        def data = @strings.join

        def values = @strings
      end

      class CAA < Resource
        TypeValue = 257

        attr_reader :flags, :tag, :value

        def initialize(flags, tag, value)
          raise ArgumentError, "flags must be in 0..255" unless (0..255).cover?(flags)
          raise ArgumentError, "tag must be 1 to 15 bytes" unless (1..15).cover?(tag.bytesize)
          @flags = flags
          @tag = tag
          @value = value
        end

        def critical? = @flags & 0x80 != 0

        def values = [@flags, @tag, @value]
      end

      # The records of the Internet class, the names that a program asks by
      module IN
        ClassValue = 1

        class A < Resource
          ClassValue = 1
          TypeValue = 1

          attr_reader :address

          def initialize(address) = @address = IPv4.create(address)

          def values = [@address]
        end

        class AAAA < Resource
          ClassValue = 1
          TypeValue = 28

          attr_reader :address

          def initialize(address) = @address = IPv6.create(address)

          def values = [@address]
        end

        class SRV < Resource
          ClassValue = 1
          TypeValue = 33

          attr_reader :priority, :weight, :port, :target

          def initialize(priority, weight, port, target)
            @priority = priority.to_int
            @weight = weight.to_int
            @port = port.to_int
            @target = Name.create(target)
          end

          def values = [@priority, @weight, @port, @target]
        end

        class ANY < Resource::ANY
          ClassValue = 1
        end

        class NS < Resource::NS
          ClassValue = 1
        end

        class CNAME < Resource::CNAME
          ClassValue = 1
        end

        class SOA < Resource::SOA
          ClassValue = 1
        end

        class PTR < Resource::PTR
          ClassValue = 1
        end

        class HINFO < Resource::HINFO
          ClassValue = 1
        end

        class MINFO < Resource::MINFO
          ClassValue = 1
        end

        class MX < Resource::MX
          ClassValue = 1
        end

        class TXT < Resource::TXT
          ClassValue = 1
        end

        class CAA < Resource::CAA
          ClassValue = 1
        end
      end
    end

    # The bytes of a reply, read from the front; a name can point back
    class Reader
      attr_accessor :at

      def initialize(data)
        @data = data
        @at = 0
        @limit = data.bytesize
      end

      def bytes(size)
        raise DecodeError, "limit exceeded" if size < 0 || @at + size > @limit
        part = @data.byteslice(@at, size)
        @at += size
        part
      end

      def u8 = bytes(1).getbyte(0)

      def u16 = bytes(2).unpack1("n")

      def u32 = bytes(4).unpack1("N")

      # A string with its length in front
      def string = bytes(u8)

      # A pointer goes to a place before the name it is in, so a reply
      # cannot send the reader around in a circle.
      def name
        labels = []
        total = 0
        back = -1
        floor = @at
        loop do
          size = u8
          if size == 0
            break
          elsif size >= 0xc0
            to = (size & 0x3f) << 8 | u8
            raise DecodeError, "non-backward name pointer" if to >= floor
            back = @at if back < 0
            floor = to
            @at = to
          elsif size > 63
            raise DecodeError, "unknown label type"
          else
            total += size + 1
            raise DecodeError, "name label data exceed 255 octets" if total > 255
            labels << bytes(size).force_encoding("UTF-8")
          end
        end
        @at = back if back >= 0
        Name.new(labels, true)
      end
    end

    # A question to a name server and its reply
    class Message
      NoError = 0
      NXDomain = 3

      attr_reader :id, :rcode, :answer

      def self.question(id, name, type_value)
        out = [id, 0x0100, 1, 0, 0, 0].pack("n6")
        total = 1
        name.labels.each do |label|
          size = label.bytesize
          total += size + 1
          raise EncodeError, "label too long: #{label}" if size > 63
          out << [size].pack("C") << label.b
        end
        raise EncodeError, "name too long: #{name}" if total > 255
        out << [0, type_value, 1].pack("Cnn")
      end

      def initialize(data)
        @reader = Reader.new(data)
        @id = @reader.u16
        @flags = @reader.u16
        @rcode = @flags & 15
        @answer = []
        @asked = []
        @counts = [@reader.u16, @reader.u16, @reader.u16, @reader.u16]
      end

      def reply? = @flags & 0x8000 != 0

      def truncated? = @flags & 0x0200 != 0

      # Reads the question. A reply is for the one asked, or it is not ours.
      def for?(name, type_value)
        @counts[0].times { @asked << [@reader.name.key, @reader.u16, @reader.u16] }
        @asked.empty? || @asked[0] == [name.key, type_value, 1]
      end

      # Each answer is the name, and the record.
      def read_answer
        @counts[1].times do
          name = @reader.name
          type = @reader.u16
          klass = @reader.u16
          ttl = @reader.u32
          size = @reader.u16
          stop = @reader.at + size
          record = klass == 1 ? read_record(type, size, stop) : Resource::Generic.new(@reader.bytes(size), type)
          raise DecodeError, "junk exists in a record" if @reader.at != stop
          record.ttl = ttl
          @answer << [name, record]
        end
      end

      private

      def read_record(type, size, stop)
        case type
        when 1 then Resource::IN::A.new(IPv4.new(@reader.bytes(4)))
        when 2 then Resource::IN::NS.new(@reader.name)
        when 5 then Resource::IN::CNAME.new(@reader.name)
        when 6
          Resource::IN::SOA.new(@reader.name, @reader.name, @reader.u32, @reader.u32, @reader.u32, @reader.u32, @reader.u32)
        when 12 then Resource::IN::PTR.new(@reader.name)
        when 13 then Resource::IN::HINFO.new(@reader.string, @reader.string)
        when 14 then Resource::IN::MINFO.new(@reader.name, @reader.name)
        when 15 then Resource::IN::MX.new(@reader.u16, @reader.name)
        when 16
          strings = []
          strings << @reader.string while @reader.at < stop
          raise DecodeError, "TXT record with no string" if strings.empty?
          Resource::IN::TXT.new(*strings)
        when 28 then Resource::IN::AAAA.new(IPv6.new(@reader.bytes(16)))
        when 33 then Resource::IN::SRV.new(@reader.u16, @reader.u16, @reader.u16, @reader.name)
        when 257
          flags = @reader.u8
          tag = @reader.string
          Resource::IN::CAA.new(flags, tag, @reader.bytes(stop - @reader.at))
        else Resource::Generic.new(@reader.bytes(size), type)
        end
      end
    end

    # Which name servers are asked, and for which names
    class Config
      class NXDomain < ResolvError
      end

      class OtherResolvError < ResolvError
      end

      InitialTimeout = 5

      # What /etc/resolv.conf says, or the file of that form
      def self.parse_resolv_conf(filename)
        nameserver = []
        search = nil
        ndots = 1
        File.readlines(filename).each do |line|
          keyword, *args = line.sub(/[#;].*/, "").split
          next if keyword.nil? || args.empty?
          case keyword
          when "nameserver" then nameserver.concat(args)
          when "domain" then search = [args[0]]
          when "search" then search = args
          when "options"
            args.each { |arg| ndots = arg[6..].to_i if arg.start_with?("ndots:") }
          end
        end
        { nameserver: nameserver, search: search, ndots: ndots }
      end

      attr_reader :nameserver_port, :ndots

      def initialize(info = nil)
        @info = info
        @timeouts = nil
        @loaded = false
        @nameserver_port = []
        @search = []
        @ndots = 1
        @raise_timeout_errors = false
      end

      def timeouts=(values)
        list = nil
        unless values.nil?
          list = values.is_a?(Array) ? values : [values]
          list.each do |value|
            raise ArgumentError, "#{value.inspect} is not numeric" unless value.is_a?(Numeric)
            raise ArgumentError, "timeout=#{value.inspect} must be positive" unless value > 0
          end
        end
        @timeouts = list
      end

      def load
        return if @loaded
        info = @info
        if info.nil?
          info = File.exist?("/etc/resolv.conf") ? Config.parse_resolv_conf("/etc/resolv.conf") : {}
        elsif info.is_a?(String)
          info = Config.parse_resolv_conf(info)
        end
        raise ArgumentError, "invalid resolv configuration: #{info.inspect}" unless info.is_a?(Hash)
        servers = info[:nameserver]
        servers = [servers] if servers.is_a?(String)
        (servers || []).each { |server| @nameserver_port << [server, Port] }
        (info[:nameserver_port] || []).each { |pair| @nameserver_port << [pair[0], pair[1] || Port] }
        @nameserver_port << ["0.0.0.0", Port] if @nameserver_port.empty?
        search = info[:search]
        search = [search] if search.is_a?(String)
        if search.nil?
          host = Socket.gethostname
          dot = host.index(".")
          search = dot ? [host[(dot + 1)..]] : []
        end
        @search = search.map { |domain| Name.create(domain).labels }
        @ndots = info[:ndots] || 1
        @raise_timeout_errors = info[:raise_timeout_errors] ? true : false
        @loaded = true
      end

      # The names to ask for name, in their order
      def candidates(name)
        return [name] if name.absolute?
        list = []
        whole = Name.new(name.labels, true)
        list << whole if @ndots <= name.length - 1
        @search.each { |domain| list << Name.new(name.labels + domain, true) }
        list << whole unless list.include?(whole)
        list
      end

      # The wait for a reply, in each round
      def rounds
        given = @timeouts
        return given if given
        second = InitialTimeout * 2.0 / @nameserver_port.length
        [InitialTimeout, second, second * 2, second * 4]
      end

      # Yields each question until one is answered. A name that no server
      # knows is an answer of nothing.
      def resolve(name)
        timed_out = false
        candidates(name).each do |candidate|
          known = true
          rounds.each do |wait|
            @nameserver_port.each do |host, port|
              begin
                yield candidate, wait, host, port
                return
              rescue NXDomain
                known = false
              rescue ResolvTimeout
              end
              break unless known
            end
            break unless known
          end
          next unless known
          timed_out = true
          raise ResolvError, "DNS resolv timeout: #{name}"
        end
      rescue ResolvError
        raise if @raise_timeout_errors && timed_out
      end
    end

    def self.open(*args)
      dns = new(*args)
      return dns unless block_given?
      begin
        yield dns
      ensure
        dns.close
      end
    end

    # The configuration is a Hash (nameserver, nameserver_port, search,
    # ndots, raise_timeout_errors), the name of a file like
    # /etc/resolv.conf, or nil for that file.
    def initialize(config_info = nil)
      @config = Config.new(config_info)
    end

    # One wait for all questions, or an Array with that of each round
    def timeouts=(values)
      @config.timeouts = values
    end

    def lazy_initialize
      @config.load
      self
    end

    # (a socket lives as long as its question)
    def close = nil

    def getaddress(name)
      each_address(name) { |address| return address }
      raise ResolvError, "DNS result has no information for #{name}"
    end

    def getaddresses(name)
      ret = []
      each_address(name) { |address| ret << address }
      ret
    end

    def each_address(name)
      each_resource(name, Resource::IN::A) { |record| yield record.address }
      each_resource(name, Resource::IN::AAAA) { |record| yield record.address } if ipv6?
      nil
    end

    def getname(address)
      each_name(address) { |name| return name }
      raise ResolvError, "DNS result has no information for #{address}"
    end

    def getnames(address)
      ret = []
      each_name(address) { |name| ret << name }
      ret
    end

    def each_name(address)
      name = reverse_name(address)
      each_resource(name, Resource::IN::PTR) { |record| yield record.name }
      nil
    end

    def getresource(name, typeclass)
      each_resource(name, typeclass) { |record| return record }
      raise ResolvError, "DNS result has no information for #{name}"
    end

    def getresources(name, typeclass)
      ret = []
      each_resource(name, typeclass) { |record| ret << record }
      ret
    end

    # The records of the kind, also those of the name that a CNAME gives
    def each_resource(name, typeclass)
      records = []
      fetch(Name.create(name), typeclass::TypeValue) do |message, asked|
        if typeclass::TypeValue == Resource::ANY::TypeValue
          message.answer.each { |_, record| records << record }
          next
        end
        wanted = asked
        2.times do
          message.answer.each do |owner, record|
            next unless owner == wanted
            if record.is_a?(typeclass)
              records << record
            elsif record.is_a?(Resource::CNAME)
              wanted = record.name
            end
          end
          break unless records.empty?
        end
      end
      records.each { |record| yield record }
      nil
    end

    private

    def ipv6?
      Socket.ip_address_list.any? { |info| info.ipv6? && !info.ipv6_loopback? && !info.ipv6_linklocal? }
    rescue SocketError, SystemCallError
      false
    end

    def reverse_name(address)
      case address
      when Name then address
      when IPv4, IPv6 then address.to_name
      else
        text = address.to_s
        if IPV4_REGEX.match?(text) then IPv4.create(text).to_name
        elsif IPV6_REGEX.match?(text) then IPv6.create(text).to_name
        else raise ResolvError, "cannot interpret as address: #{address}"
        end
      end
    end

    def fetch(name, type_value)
      lazy_initialize
      @config.resolve(name) do |candidate, wait, host, port|
        # a number that nobody can guess, so that a forged reply is not taken
        id = Random.urandom(2).unpack1("n")
        question = Message.question(id, candidate, type_value)
        message = ask_udp(question, id, candidate, type_value, wait, host, port)
        message = ask_tcp(question, id, candidate, type_value, wait, host, port) if message.truncated?
        case message.rcode
        when Message::NoError
          begin
            message.read_answer
          rescue DecodeError => e
            raise Config::OtherResolvError, e.message
          end
          yield message, candidate
        when Message::NXDomain
          raise Config::NXDomain, candidate.to_s
        else
          raise Config::OtherResolvError, candidate.to_s
        end
      end
    end

    def now = Process.clock_gettime(Process::CLOCK_MONOTONIC)

    # Waits until the socket has something to read
    def await(sock, stop)
      left = stop - now
      raise ResolvTimeout, "DNS resolv timeout" if left <= 0 || IO.select([sock], nil, nil, left).nil?
    end

    # The message when it is the reply to the question, else nil
    def reply(data, id, name, type_value)
      message = Message.new(data)
      message.reply? && message.id == id && message.for?(name, type_value) ? message : nil
    rescue DecodeError
      nil
    end

    def ask_udp(question, id, name, type_value, wait, host, port)
      stop = now + wait
      sock = UDPSocket.new(host.include?(":") ? Socket::AF_INET6 : Socket::AF_INET)
      begin
        # (connected: the system drops what comes from another address)
        sock.connect(host, port)
        sock.send(question, 0)
        loop do
          await(sock, stop)
          message = reply(sock.recv(65_535), id, name, type_value)
          return message if message
        end
      rescue SystemCallError
        # nobody listens there: the next name server
        raise ResolvTimeout, "DNS resolv timeout"
      ensure
        sock.close
      end
    end

    def ask_tcp(question, id, name, type_value, wait, host, port)
      stop = now + wait
      sock = Timeout.timeout(wait) { TCPSocket.new(host, port) }
      begin
        sock.write([question.bytesize].pack("n") + question)
        size = read_exactly(sock, 2, stop).unpack1("n")
        message = reply(read_exactly(sock, size, stop), id, name, type_value)
        raise Config::OtherResolvError, "unexpected reply for #{name}" if message.nil?
        message
      ensure
        sock.close
      end
    rescue SystemCallError, IOError, Timeout::Error
      raise ResolvTimeout, "DNS resolv timeout"
    end

    def read_exactly(sock, size, stop)
      data = "".b
      while data.bytesize < size
        await(sock, stop)
        data << sock.readpartial(size - data.bytesize)
      end
      data
    end
  end
end
