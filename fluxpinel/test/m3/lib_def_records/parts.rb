# frozen_string_literal: true

module Parts
  SEEN = []

  class Watch
    # a hook that reads the def as soon as it is there
    def self.method_added(name)
      m = instance_method(name)
      SEEN << [name, m.arity, m.parameters.size, m.source_location[1]]
      super
    end

    def nothing; end
    def nothing_with(a, b = 1, *c, d:, e: 2, **f, &g); end
    def one(a) a end
    def self.on_self(a, (b, c), *d, e, f: b, **) = nil
    private def hidden(x, y = x)
      [x, y]
    end
    ruby2_keywords def passes(*args)
      Hash.ruby2_keywords_hash?(args.last)
    end
    def -@
      :minus
    end
    def []=(i, v)
      (@set ||= []) << [i, v]
    end
    def set = @set
  end

  class Defaults
    def heredoc(a = <<~ONE, b = <<~TWO)
      first
    ONE
      second #{a}
    TWO
      [a, b]
    end
    def heredoc_behind(a = <<~ONE); [a, __LINE__]; end
      behind the end
    ONE
    def flips(x, y = ((x == 2)..(x == 4) ? :on : :off))
      y
    end
    def procs(a, f = -> { a += 1 })
      f.call
      [a, f]
    end
    def fails(a, b = raise("in a default"))
      b
    end
    def after(a, b = a * 2, *c, d, k: b + 1, **o)
      [a, b, c, d, k, o]
    end
    def under(_, _, _x, _x = 3)
      [_, _x]
    end
  end

  class Up
    def pass(a, b = 2, *c, d, k: 3, **o, &blk) = [a, b, c, d, k, o, blk&.call]
    def none(*) = :none
    def fresh(a, b = a, *c, k: 3) = [a, b, c, k]
  end
  class Down < Up
    def pass(a, b = 5, *c, d, k: 6, **o, &blk)
      a = [a]
      super
    end
    def none(*)
      super
    end
  end

  # one def that runs many times
  MANY = [1, 2, 3].map do |i|
    Class.new do
      define_singleton_method(:i) { i }
      def again(a, b = self.class.i)
        [a, b, /x(y)/]
      end
      def self.klass_again(a = i)
        a
      end
      alias_method :same, :again
    end
  end

  KEPT = proc do |k|
    k.class_eval do
      def late(a, b: 1)
        [a, b, __method__]
      end
    end
  end

  OBJ = Object.new
  def OBJ.own(a, *b)
    [a, b, self.equal?(OBJ)]
  end
  HOLD = [Object.new]
  def (HOLD.first).own(a = 1)
    [:paren, a]
  end
  def (HOLD[0]).other; :index; end

  def self.outer
    def self.inner(x = 1)
      [:inner, x]
    end
    inner(2)
  end

  module Refined
    refine Integer do
      def doubled(by = 2)
        self * by
      end
    end
  end

  def raises(a,
             b = 1)
    raise ArgumentError, "from raises" if a == 1
    nil.nope
  end
  module_function :raises

  if SEEN.empty?
    def self.never(a) a end
  end

  TEXT = <<~A; def self.after_text(x)
    p :not_code
  A
    [x, TEXT]
  end
end
