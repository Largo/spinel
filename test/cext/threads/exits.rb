require_relative 'cxl_sample'
# A block that leaves its C call early leaves the extension lock with it.
def return_from_block = CxlSample.callback { |n| return n + 4 }
threads = Array.new(4) do
  Thread.new do
    total = 0
    200.times do
      total += CxlSample.callback { |n| break n + 4 }
      total += catch(:out) { CxlSample.callback { |n| throw :out, n + 4 } }
      total += return_from_block
    end
    total
  end
end
p threads.map(&:value)
