# File.new on a descriptor, with autoclose: and path:, as the gem logger opens its probe
require "tmpdir"
path = File.join(Dir.tmpdir, "lg_test_#{$$}.log")
r, w = IO.pipe
f = File.new(w.fileno, autoclose: false); f.write("abc"); f.flush; p r.readpartial(3), f.autoclose?
File.open(path, "w") { |x| g = File.new(x.fileno, autoclose: false, path: "nm"); g << "q"; g.flush; p g.path }
p File.read(path); File.delete(path)
