require_relative 'unwinds'

class Array
  def thrown = catch(:inner) { throw :inner, "inner" }
end

def returned(log) = CextUnwinds.ensured(log) { |_| return "returned" }
def returned_past(log)
  CextUnwinds.ensured(log) { |a| CextUnwinds.ensured(a) { |_| return "past two" } }
end

3.times do |i|
  log = [i]
  p CextUnwinds.ensured(log) { |_| break "broken" }
  p returned(log), returned_past(log)
  p catch(:tag) { CextUnwinds.ensured(log) { |a| throw :tag, a.dup } }
  p log

  log = [i]
  p CextUnwinds.ensured_busy(log) { |_| break "broken #{i}" }
  p catch(:tag) { CextUnwinds.ensured_busy(log) { |_| throw :tag, "thrown #{i}" } }
  p log

  log = [i]
  p CextUnwinds.rescue_all(log) { |_| break 5 }
  p catch(:tag) { CextUnwinds.rescue_all(log) { |_| throw :tag, 6 } }
  p CextUnwinds.rescue_all(log) { |_| raise "rescued" }
  p log

  p CextUnwinds.swallowed([]) { |_| 7 }
  p CextUnwinds.swallowed([]) { |_| raise "swallowed" }
  p CextUnwinds.swallowed([]) { |_| break 8 }
  p catch(:tag) { CextUnwinds.swallowed([]) { |_| throw :tag, 9 } }

  log = [i]
  p CextUnwinds.jumped(log) { |_| break "jumped" }
  p catch(:tag) { CextUnwinds.jumped(log) { |_| throw :tag, "far" } }
  begin
    CextUnwinds.jumped(log) { |_| raise ArgumentError, "raised" }
  rescue ArgumentError => e
    p e.message
  end
  p log

  log = []
  got = catch(:outer) do
    CextUnwinds.ensured(log) do |a|
      CextUnwinds.ensured(a) do |b|
        throw :outer, "outer"
      ensure
        b << "ruby"
      end
    end
  end
  p got, log
end

# what leaves a rescue on its way into C is handled no more, however often it does
def from_rescue
  begin
    raise "inner"
  rescue
    yield
  end
end
def returned = CextUnwinds.swallowed([]) { |_| from_rescue { return 1 } }
1100.times do
  CextUnwinds.swallowed([]) { |_| from_rescue { raise "outer" } }
  CextUnwinds.rescue_all([]) { |_| from_rescue { raise "outer" } }
  catch(:tag) { CextUnwinds.swallowed([]) { |_| from_rescue { throw :tag } } }
  returned
end
p $!
