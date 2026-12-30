# (a required file: its code runs one time, and only defs and the blocks that something holds stay)
module Once
  BIG = [123_456_789_012_345_678_901_234_567_890, 3r, 1.5r, 2i, 7e3, 0x1ffff_ffff_ffff_ffff_ffff]
  TEXT = ["tab\tand \u00e9", 'plain', "a#{BIG[1]}b\n", :"sym bol", :"e\u00e9", %w[x y\ z], `echo sh\\\\ell`]
  KEEP = []
  n = 0
  total = 0
  while n < 40
    n += 1
    total += [n, 1].sum { |x| x * 2 }
  end
  until n.zero? do n -= 1 end
  TOTAL = [n, total]

  # a block that stays in one that goes, one that goes in one that stays, and a class in both
  3.times do |i|
    seen = i * 10
    [1, 2].each { |k| KEEP << proc { |a = "d\u00e9f", *r| [seen, i, k, a, r].tap { |z| z.each { |q| q } } } if k == i }
    KEEP << -> { [5, 6].map { |v| v + seen } } if i == 2
    Object.const_set(:"InBlock#{i}", Class.new {
      define_method(:"m#{i}") { |x = seen| [x, i] }
      class << self
        def made = [name, instance_methods(false)]
        attr_accessor :val
      end
    })
  end
  2.times { |i|
    class Inner
      LIST ||= []
      LIST << [:run, LIST.size]
      def go(a, b = "q\tq", *c, k: :"k k", **o, &blk) = [a, b, c, k, o.to_a, blk && blk.(a)]
    end
  }
  class Broken
    x = 5
    HELD = binding
    begin
      raise "no\n"
    rescue => e
      MSG = e.message
    else
      MSG = nil
    ensure
      DONE = [x, 4.times.map { |j| j if j > 1 }]
    end
  end
  class Asg
    attr_accessor :some_name, :list
    def initialize = (@list = [1, 2])
    def run(s)
      self.some_name ||= "first"
      self.some_name &&= some_name + "!"
      self.some_name += "?"
      list[0] += 5
      list[1] ||= 3
      @n ||= 1
      @n += 2
      a, (b, *c), @d = 1, [2, 3, 4], 5
      if /(?<year>\d+)\/(?<month>\d+)/ =~ s
        [some_name, list, @n, a, b, c, @d, year, month]
      end
    end
  end
  AT_LINE = __LINE__
  RX = /p\/#{TEXT[1]}\d\u00e9/i
end
