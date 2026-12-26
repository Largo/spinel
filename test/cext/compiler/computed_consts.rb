require_relative "computed_consts"

class Sample
  def initialize(a) = @a = a
  attr_reader :a
end
module Deep
  class Inner; end
  LIMIT = 3
end
Pair = Struct.new(:a)
TOP = [1]
class Below < Sample
  OWN = :own
  def self.own = OWN
end

def try
  yield
rescue NameError => e
  "#{e.class}: #{e.message}"
end
# No class of the program stands as a value here, and no constant's name in a string of its own.
def named(text) = text.delete("_")
object = ComputedConsts.top(named("Sam_ple")).superclass
%w[Sam_ple De_ep Pa_ir TO_P Be_low No_pe].each do |text|
  name = named(text)
  p ComputedConsts.defined(object, name), try { ComputedConsts.top(name) }, try { ComputedConsts.get(object, name) }, try { ComputedConsts.get_at(object, name) }
end
p ComputedConsts.defined(object, named("Str_ing")), ComputedConsts.defined(object, named("Compar_able"))
deep, sample, below = %w[De_ep Sam_ple Be_low].map { |text| ComputedConsts.top(named(text)) }
%w[In_ner LI_MIT No_pe].each { |text| p ComputedConsts.defined(deep, named(text)), try { ComputedConsts.get_at(deep, named(text)) } }
p try { ComputedConsts.get(sample, named("Pa_ir")) }, ComputedConsts.defined(sample, named("Pa_ir"))
p ComputedConsts.get(below, named("OW_N")), ComputedConsts.defined(below, named("OW_N")), ComputedConsts.defined(sample, named("OW_N"))
p ComputedConsts.top(named("Sam_ple")).new(4).a, ComputedConsts.top(named("Pa_ir")).new(5).a
