# pgo_train.rb -- the measured run of `make pgo` when PGO_RUN names no other.
#
# Usage: ruby tools/pgo_train.rb FLUXPINEL
#
# Runs the benchmarks of spinel and the test programs of Fluxpinel, which
# together use most of the interpreter. Nothing looks at what they print:
# some need what a machine does not have, and stop early.

require "etc"
require "timeout"

fluxpinel = File.expand_path(ARGV.fetch(0))
root = File.expand_path("../..", __dir__)
files = Dir.glob(File.join(root, "benchmark/bm_*.rb")).sort +
        Dir.glob(File.join(root, "fluxpinel/test/m{2,3}/*.rb")).sort
abort "pgo_train: no programs in #{root}, give a command in PGO_RUN" if files.empty?

queue = Queue.new
files.each { |f| queue << f }
queue.close
quiet = { in: File::NULL, out: File::NULL, err: File::NULL, pgroup: true }
Array.new(Etc.nprocessors) do
  Thread.new do
    while (f = queue.pop)
      pid = spawn(fluxpinel, f, quiet.merge(chdir: f.include?("/benchmark/") ? root : File.join(root, "fluxpinel")))
      begin
        Timeout.timeout(120) { Process.wait(pid) }
      rescue Timeout::Error
        Process.kill(:KILL, -pid)
        Process.wait(pid)
      end
    end
  end
end.each(&:join)
puts "pgo_train: ran #{files.size} programs"
