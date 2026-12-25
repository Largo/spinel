# A computed `timeout=` on a boxed receiver that may be a class with a def of
# the writer, one with an attr_accessor of it, or an IO: the IO's arm is
# written once.
class WithDef
  attr_reader :t
  def timeout=(v)
    @t = v
  end
end

class WithAttr
  attr_accessor :timeout
end

objs = [WithDef.new, WithAttr.new, $stdin, 3]
objs.first(3).each { |x| x.timeout = 5 }
p objs[0].t, objs[1].timeout, objs[2].timeout
p objs[1].public_send(:timeout=, 6)
p objs[1].timeout
p objs[2].public_send(:timeout=, 7).equal?($stdin)
p $stdin.timeout
begin
  objs[3].public_send(:timeout=, 1)
rescue NoMethodError => e
  puts e.message.tr("`", "'")
end
