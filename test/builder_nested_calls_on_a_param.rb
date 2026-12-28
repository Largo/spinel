# Nested blocks handed to a builder held in a parameter, `s.foo { s.bar { @value } }`, where the builder yields or
# instance_evals by an arity known at run time: each block runs on the builder in the one case and on its maker in the
# other, and a block that reads no self runs alike on both.
class Picks
  def initialize(arity)
    @arity = arity
    @value = :builder
  end

  def method_missing(name, *args, &block) = insert(&block)

  def respond_to_missing?(name, all = false) = true

  def insert(&block)
    @arity ||= block.arity
    if @arity <= 0
      instance_eval(&block)
    else
      yield(self)
    end
  end
end

class Maker
  def initialize = @value = :maker

  def name = :page

  def one(s) = s.first { @value }

  def no_self(s) = s.first { 5 }

  def two(s) = s.first { s.second { @value } }

  def two_no_self(s) = s.first { s.second { [7] } }

  def answered(s) = s.insert { s.insert { @value } }

  def of_class(s) = s.first { s.second { self.class } }

  def held(s) = s.first { v = @value; [v, s.second { [v, @value] }] }

  def by_param(s) = s.first { |x| x.second { |y| y.third { name } } }
end

m = Maker.new
[1, nil].each do |arity|
  p m.one(Picks.new(arity))
  p m.no_self(Picks.new(arity))
  p m.two(Picks.new(arity))
  p m.two_no_self(Picks.new(arity))
  p m.answered(Picks.new(arity))
  p m.of_class(Picks.new(arity))
  p m.held(Picks.new(arity))
end
p m.by_param(Picks.new(1))
