# File.new on a descriptor, with autoclose: and path:, as the gem logger opens its probe
require "tmpdir"
path = File.join(Dir.tmpdir, "lg_test_#{$$}.log")
r, w = IO.pipe
f = File.new(w.fileno, autoclose: false); f.write("abc"); f.flush; p r.readpartial(3), f.autoclose?
File.open(path, "w") { |x| g = File.new(x.fileno, autoclose: false, path: "nm"); g << "q"; g.flush; p g.path }
p File.read(path); File.delete(path)
# a mode the descriptor cannot serve, or a path that is no String, leaves the descriptor open
r2, w2 = IO.pipe
begin; File.new(r2.fileno, "w"); rescue SystemCallError => e; p e.class; end
begin; File.new(w2.fileno, path: Object.new); rescue TypeError => e; p e.class; end
GC.start
w2.write("still"); w2.close; p r2.read, r2.closed?
