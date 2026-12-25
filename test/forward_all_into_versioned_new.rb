# `...` handed to a class method defined in versions (`R.new` answers before
# and after the class gets its own `new`), one that yields and takes options
# and keywords.
module N
  module X
    class R
    end
  end
end
module N
  module P
    def self.mk(s) = N::X::R.new
  end
end
N::P.mk(1) if ARGV.size > 5
module N
  module X
    class << self
      # makes one
      def R(...)
        R.new(...)
      end
    end
  end
end
module N
  module X
    class R
      attr_reader :a
      class << self
        def from_memory(s, u, e, o)
          r = allocate
          r.set(s, u, o)
          r
        end
      end
      def self.new(
        s, u_ = nil, e_ = nil, o_ = 3,
        u: u_, e: e_, o: o_
      )
        o = o + 1 if Integer === o
        yield o if block_given?
        return R.from_memory(s.read, u, e, o) if s.respond_to?(:read)
        R.from_memory(s, u, e, o.to_i)
      end
      def set(s, u, o)
        @a = [s, u, o]
      end
    end
  end
end
def try(n)
  puts "#{n}: #{yield.inspect}"
end
try("a") { N::X::R("abc").a }
s = +"ab"
s << "c"
try("b") { N::X::R(s).a }
try("c") { N::X::R("x", u: "url").a }
try("d") { N::X::R("y") { |o| o }.a }
