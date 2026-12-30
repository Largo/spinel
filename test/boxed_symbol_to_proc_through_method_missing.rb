# A proxy whose method_missing sends each name on answers to_proc for the Symbol
# it holds, though the program spells the name as a call or a block argument
# alone: the send of any name has an arm of to_proc for a Symbol there.
class Proxy
  def initialize(target) = @target = target
  def method_missing(name, *args, &block) = @target.__send__(name, *args, &block)
  def respond_to_missing?(name, all = false) = @target.respond_to?(name, all)
end

def t(l)
  r = yield
  puts "#{l}: #{r.inspect}"
rescue NoMethodError, TypeError => e
  puts "#{l}: #{e.class}: #{e.message.sub(/ \(expected Proc\)/, "")}"
end

t("call") { Proxy.new(:upcase).to_proc.call("a") }
t("block argument") { %w[a b].map(&Proxy.new(:upcase)) }
t("held") { a = [Proxy.new(:upcase), Proxy.new([1])]; a[0].to_proc.call("a") }
t("an Array") { Proxy.new([1]).to_proc }
t("size") { Proxy.new([1, 2]).size }
