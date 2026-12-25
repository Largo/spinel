# The code that ran once, and what it leaves behind
module Ran
  LIST = [1, 2.5, "three", :four, /five\d/, 6r, 7i, 0xffff_ffff_ffff_ffff_ffff, { a: [1, { b: "c" }] }, %w[x y], `true`]
  TEXT = <<~EOS + "tail #{1 + 1}"
    a heredoc #{:x}
  EOS
  RES = [/plain/, /in#{1}terp/, /once#{2}/o]

  PROCS = []
  seen = "a local of the module"
  PROCS << proc { |x = 5, *r, k: 6, &b| [x, r, k, seen, b] } << ->(y) { seen = [seen, y] }
  PROCS << binding
  [10, 20].each do |n|
    inner = n + 1
    PROCS << lambda { inner += 1 } if n == 20
    define_method(:"m#{n}") { |z = inner| [z, n, seen, __method__] }
    [n].each { |q| PROCS << binding if q == 20 }
  end
  PROCS << :upcase.to_proc << method(:puts)
  ENUM = Enumerator.new { |y| y << 1; [2, 3].each { |v| y << v } }
  LAZY = (1..Float::INFINITY).lazy.map { |v| v * 3 }.select { |v| v.even? }
  FIBER = Fiber.new { |a| b = Fiber.yield(a + 1); [a, b, seen] }
  FIBER_1 = FIBER.resume(1)
  THREAD = Thread.new { Thread.pass; [1, 2].map { |v| v + 1 } }
  HASH = Hash.new { |h, k| h[k] = "made #{k}" }

  class Base
    attr_reader :v
    def initialize(v) = @v = v
    def one; @v; end
    def two; [<<A, @v]; end
of a heredoc behind the end
A
    def <<(o); [self.class, :shovel, o]; end
    def self.each_kind; return to_enum(:each_kind) unless block_given?; yield 1; yield 2; end
    class << self
      attr_accessor :conf
      def hook(&blk) = (@hooks ||= []) << blk
      def run = @hooks.map(&:call)
      private def hidden = :hidden
    end
    hook { conf }
    self.conf = { list: LIST.size }
    hook do
      [name, instance_method(:one).name]
    end
  begin
    raise "in a class body"
  rescue => e
    ERR = e
  ensure
    CLEAN = :up
  end
  end

  class Err < Base
    def three = super() rescue :no_super
    begin
      nosuch_name
    rescue NameError => e
      NAME_ERR = e
    end
  rescue
    nil
  end
  S = Struct.new(:a, :b) do
    def sum; a + b; end
    X = 1
  end
  K = Class.new(Base) { def k; [:k, v]; end; include(Module.new { def from_mod; :from_mod; end }) }
  case [1, [2, 3]]
  in [Integer => a, [b, *c]] then PATTERN = [a, b, c]
  end
  w = 0
  w += 1 while w < 5
  W = w
  autoload :Later, File.join(__dir__, "later")
end

module Kernel
  def ran_kernel; :ran_kernel; end
end
at_exit { puts "at exit #{Ran::W}" }
END { puts "END of the file" }
