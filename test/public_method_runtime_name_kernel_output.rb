# A run-time name's public_method on a boxed receiver that may be Kernel
# itself, where a class of the program has methods named as Kernel's output
# functions: Kernel's own arm of each name takes no block.
class Sink
  def warn(m = nil) = :warn
  def puts(s = "") = :puts
  def p(*a) = :p
  def printf(*a) = :printf
  def print(*a) = :print
end

objs = [Sink.new, Kernel, "abc", 3, nil]
names = %w[puts print p printf warn].map(&:to_sym)
names.each do |n|
  objs.each do |x|
    begin
      m = x.public_method(n)
      r = m.call
      $stdout.flush
      puts "#{n} #{x.class}: #{r.inspect}"
    rescue NameError
      puts "#{n} #{x.class}: private"
    end
  end
end
