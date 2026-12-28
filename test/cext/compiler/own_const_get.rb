require_relative "own_const_get"

class Probe
  LIMIT = 42
  def self.const_get(name) = [:own, name]
  def self.const_defined?(*names) = names
end
module Asked
  def const_get(name) = "asked #{name}"
end
class Extended
  extend Asked
  LIMIT = 2.5
end
class Options
  LIMIT = :limit
  def const_get(name) = 7
end
class Plain
  𝐀b = 1 # (a capital without a small letter)
end
LIMIT = :top

p Probe.const_get(:LIMIT), Extended.const_get(:LIMIT), Options.new.const_get(:LIMIT), Probe.const_defined?(:A, 1)
all = [Probe, Extended, Options, Plain]
all.each { |k| p [k, OwnConstGet.limit(k), OwnConstGet.by_id(k, :LIMIT), OwnConstGet.by_id(k, :Probe)] }
p OwnConstGet.limit(Probe) + 1, OwnConstGet.asked
all.each do |k|
  p [k, %i[LIMIT Probe Bad! Bad? A=  A::B Lim\ it É a @a A.b None 𝐀b 𝐀c].map { |n| [n, OwnConstGet.defined_at(k, n), OwnConstGet.defined_in(k, n)] }]
end

module Host; end
Host::DATA = [[1]]
Plain::LATER ||= [[1, 2]]
class Plain
  DATA ||= [[3]]
end
LATER ||= [[4]]
class Options
  PAIR, REST = [[5]], 6
end
Host::PAIR, Host::REST = [[7, 8]], 9
p OwnConstGet.push_data(Host, "x"), OwnConstGet.push_data(Plain, :y), OwnConstGet.push_later(Plain, nil), OwnConstGet.push_later(Host.class, 1.5)
p OwnConstGet.push_pair(Options, "p"), OwnConstGet.push_pair(Host, "q")
p Host::DATA, Plain::DATA, Plain::LATER, LATER, Options::PAIR, Host::PAIR, Options::REST + Host::REST
p Host::DATA[0].map(&:to_s), OwnConstGet.by_id(Options, :REST), OwnConstGet.by_id(Host, :REST)

# (a name that is no constant's: C asks without an exception, which would take the one the program ends with)
at_exit do
  p $!.class, OwnConstGet.defined_in(Plain, :b!), OwnConstGet.defined_at(Plain, :zz), $!.class
end
exit
