require_relative 'block_exits'

class ExitThrower
  def run = throw(:out, 500)
end

def try(label)
  p [label, yield]
rescue Exception => e
  p [label, e.class, e.message]
end
def return_from_block = CextExits.once(5) { |y| return y * 1000 }
def return_through_ensure
  CextExits.once(5) do |y|
    begin
      return y * 1000
    ensure
      $ensured += 1
    end
  end
end
def return_from_variadic = CextExits.once_v(5) { |y| return y * 1000 }
def given_after_break
  CextExits.given_after(1) { |v| CextExits.once(v) { |w| break w }; v }
end
def outer_has_no_block = CextExits.given
$ensured = 0

# An inner call left early, inside the block of an outer call that goes on.
try(:break) { CextExits.twice(1, 2) { |x| x + CextExits.once(5) { |y| break y * 10 } } }
try(:throw) { CextExits.twice(1, 2) { |x| x + catch(:out) { CextExits.once(5) { |y| throw :out, y * 100 } } } }
try(:return) { CextExits.twice(1, 2) { |x| x + return_from_block } }
try(:raise) do
  CextExits.twice(1, 2) do |x|
    x + begin
      CextExits.once(5) { |y| raise "boom" }
    rescue => e
      7
    end
  end
end
try(:next) { CextExits.twice(1, 2) { |x| CextExits.once(5) { |y| next y }; x } }

# The same exits by way of an ensure clause, which runs before the landing.
try(:break_ensure) do
  CextExits.twice(1, 2) do |x|
    x + CextExits.once(5) do |y|
      begin
        break y * 10
      ensure
        $ensured += 1
      end
    end
  end
end
try(:throw_ensure) do
  CextExits.twice(1, 2) do |x|
    x + catch(:out) do
      CextExits.once(5) do |y|
        begin
          throw :out, y * 100
        ensure
          $ensured += 1
        end
      end
    end
  end
end
try(:return_ensure) { CextExits.twice(1, 2) { |x| x + return_through_ensure } }
p $ensured

# Methods that take their arguments as an array.
try(:variadic_break) { CextExits.twice_v(1, 2) { |x| x + CextExits.once_v(5) { |y| break y * 10 } } }
try(:variadic_throw) { CextExits.twice_v(1, 2) { |x| x + catch(:out) { CextExits.once_v(5) { |y| throw :out, y * 100 } } } }
try(:variadic_return) { CextExits.twice_v(1, 2) { |x| x + return_from_variadic } }

# A throw from a method C called, past the C frame.
try(:funcall_throw) { CextExits.twice(1, 2) { |x| x + catch(:out) { CextExits.run(ExitThrower.new) } } }

# The block of an abandoned call is no longer the current one.
try(:given_after_break) { given_after_break }
try(:no_block) { CextExits.once(1) { |v| CextExits.once(2) { |w| break w }; outer_has_no_block } }

# What an abandoned call made is not kept alive.
def leave_by(mode)
  case mode
  when :break then CextExits.each_item(3) { |item| break }
  when :throw then catch(:out) { CextExits.each_item(3) { |item| throw :out } }
  when :return then CextExits.each_item(3) { |item| return }
  end
end
[:break, :throw, :return].each do |mode|
  i = 0
  while i < 2000
    leave_by(mode)
    i += 1
  end
  GC.start
  p [mode, CextExits.mostly_freed]
end
