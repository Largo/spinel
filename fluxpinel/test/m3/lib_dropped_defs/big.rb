# frozen_string_literal: true

module Big
  K = "const"

  class Base
    def initialize(a, b = 2, *r, k: 3, **o, &blk)
      @a = a
      @b = b
      @r, @k, @o = r, k, o
      @blk = blk
      # a comment that makes the body longer than the limit, so that the tree of it
      # is dropped after the load, and comes back at the first call of the method
      @lit = "literal"
    end

    def text
      s = <<~ONE + <<~TWO
        first #{@a} heredoc with "quotes" and 'more' of them, long enough to count
          indented #{[1, 2].map { |x| <<~IN }.join}
            inner #{x}
          IN
      ONE
        second heredoc after the first, #{K} and __END__ and def x; end and =begin
      TWO
      s
    end

    def blocks(list)
      return enum_for(:blocks, list) unless block_given?

      list.each_with_index do |x, i|
        next if x.nil?
        break :broke if x == :stop
        yield x, i, (it_sum = [1, 2, 3].sum { it * 2 }), [3, 4].map { _1 + it_sum }
      end
      # padding padding padding padding padding padding padding padding padding
    end

    def nested
      self.class.define_method(:defined_inside) { |z = 5| [z, @a, __method__] }
      def inner_def(x)
        # an inner def of a dropped body: padding padding padding padding padding
        # padding padding padding padding padding padding padding padding padding
        # padding padding padding padding padding padding padding padding padding
        [:inner, x, __method__, __LINE__]
      end
      [inner_def(1), defined_inside, defined_inside(6)]
    end

    def line = [__LINE__, __method__, "endless def with a body that is long enough to pass the limit of bytes but is not dropped, as it has no end keyword of its own, padding padding padding padding padding padding"]

    def fails(kind)
      # padding padding padding padding padding padding padding padding padding
      # padding padding padding padding padding padding padding padding padding
      case kind
      when :raise then raise ArgumentError, "from a dropped body"
      when :nomethod then nil.nope
      when :frozen then "lit" << "x"
      end
    rescue ArgumentError => e
      [e.message, e.backtrace_locations.first.lineno, __LINE__]
    ensure
      (@log ||= []) << kind
    end

    def match(s)
      # padding padding padding padding padding padding padding padding padding
      # padding padding padding padding padding padding padding padding padding
      if /(?<year>\d+)-(?<mon>\d+)/ =~ s
        [year, mon, $~[0], $1, $']
      else
        [year, mon, $~]
      end
    end

    def flip(r)
      # a flip-flop keeps its body: padding padding padding padding padding padding
      # padding padding padding padding padding padding padding padding padding
      r.select { |x| true if (x == 2)..(x == 4) }
    end

    private def hidden(x)
      # padding padding padding padding padding padding padding padding padding
      # padding padding padding padding padding padding padding padding padding
      x.then { |v| binding.local_variables.sort + [v] }
    end

    def self.build(...)
      # padding padding padding padding padding padding padding padding padding
      # padding padding padding padding padding padding padding padding padding
      new(...)
    end
  end

  class Sub < Base
    def text
      # padding padding padding padding padding padding padding padding padding
      # padding padding padding padding padding padding padding padding padding
      super.lines.size
    end

    def ünïcode(größe = "ß", *, **nil)
      # padding padding padding padding padding padding padding padding padding
      # ä ö ü padding padding padding padding padding padding padding padding
      "#{größe}é".then { |s| [s, s.bytesize, s.frozen?, "é".frozen?] }
    end

    def pattern(h)
      # padding padding padding padding padding padding padding padding padding
      # padding padding padding padding padding padding padding padding padding
      case h
      in { name: String => name, tags: [first, *rest] } if rest.any? then [name, first, rest]
      in [Integer | Float => n, *] then n
      in nil then :nil
      else :other
      end
    end

    def tail(n)
      while n > 0
        n -= 1
        redo_it = false
        next if n.odd?
        begin
          raise "again" if n == 4
        rescue
          n = 3
          retry
        end
      end
      # padding padding padding padding padding padding padding padding padding
      n
    end end
end
