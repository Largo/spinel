# respond_to? with a name only the run knows, on class values, where Module holds the name late: its own def and one
# of a module it includes, both removed again, beside a class that extends an unrelated module.
module Probe; end
module Other
  def other = :other
end
class Module
  include Probe
end
class Extends
  extend Other
end
class Plain; end
def ask(k, n) = k.respond_to?(n)
def show(names)
  [Extends, Plain].each { |k| puts "#{k} #{names.map { |n| ask(k, n) }.join(" ")}" }
end
names = ARGV.empty? ? %w[probe in_module other missing] : ARGV
show(names)
module Probe
  def probe = :probe
end
class Module
  def in_module = :in_module
end
show(names)
module Probe
  undef probe
end
class Module
  remove_method :in_module
end
show(names)
