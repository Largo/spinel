# `alias_method :m, :m` below m's def says that a later def of m is meant: the method stays as it is, in a program whose
# files are loaded in methods too, where nothing orders the alias with the other file's def.
require_relative "alias_to_itself_lib/first"
p Redefined.path("a"), Redefined.named, Redefined.new.v
Redefined.setup
p Redefined.path("a")

class Kept
  def m = :m
  alias m m
  alias_method "m", :m
  protected def n = :n
  alias_method :n, :n
  def call(other) = [other.n, other.m]
end
p Kept.new.call(Kept.new), Kept.new.method(:m).name, Kept.instance_method(:n).owner
begin
  Kept.new.n
rescue NoMethodError => e
  puts e.message[/\Aprotected method 'n' called for/]
end
p((class Kept; def last = 1; alias_method :last, :last; end))
