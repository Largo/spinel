require_relative 'cxl_sample'
# A finished thread takes its C call state with it: 40000 threads that each
# called C, after 10000 have warmed the heap up, need no more memory.
def resident
  status = '/proc/self/status'
  File.exist?(status) ? File.read(status)[/VmRSS:\s+(\d+)/, 1].to_i : 0
end
def threads(count)
  count.times { Thread.new { CxlSample.string_callback { |text| text.length } }.value }
  GC.start
  resident
end
before = threads(10_000)
grown = threads(40_000) - before
puts grown < 8_000 ? 'released' : "grown by #{grown} kB"
