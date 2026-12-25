require_relative 'cxl_sample'
# The program ends inside a C call while another thread waits for the lock.
other = Thread.new { sleep 0.1; CxlSample.serialized }
Thread.new { loop { CxlSample.serialized } }
at_exit { puts "other: #{other.value}" }
case ARGV[0]
when 'failure' then CxlSample.failure
when 'failure_v' then CxlSample.failure_v
when 'exit' then CxlSample.callback { exit 3 }
when 'nested' then CxlSample.callback { CxlSample.callback { exit 3 } }
end
