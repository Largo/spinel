require_relative 'made_thread'
made = MadeThread.make { |own| [own.class, 42] }
p made.class, made.value
r, w = IO.pipe
reader = MadeThread.make { |own| [own.alive?, r.gets] }
w << "from main\n"
w.flush
p reader.join.equal?(reader), reader.value
failed = MadeThread.make { |own| own.report_on_exception = false; raise ArgumentError, "in the thread" }
begin
  failed.join
rescue ArgumentError => e
  puts e.message
end
