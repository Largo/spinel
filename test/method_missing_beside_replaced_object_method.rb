# Objects of a class with a method_missing answer a method every object has,
# also where a method's class_eval gives Object another version of it later.
class Proxy
  def method_missing(name, *args, &block) = [:missing, name, args]
  def respond_to_missing?(*) = true
  def bare = conv(1)
  def bare_top = top(1)
end

class Plain
  def bare = conv(1)
end

module Kernel
  private

  def conv(object, opts = nil) = "kernel #{object.inspect} #{opts.inspect}"
end

def top(object) = "main #{object.inspect}"

def replace
  Object.class_eval do
    def conv(*args) = "object #{args}"
    def top(*args) = "object top #{args}"
    private :conv, :top
  end
end

def send_to(object, name, *args) = object.__send__(name, *args)

def report
  p Proxy.new.bare, Proxy.new.bare_top, Plain.new.bare
  [Proxy.new, Plain.new, 1, nil].each { |o| p o.__send__(:conv, 1), send_to(o, ARGV[0] || :conv, 1, 2) }
  p send_to(Proxy.new, ARGV[0] || :other, 1), Proxy.new.other(2)
end

report
replace
report
