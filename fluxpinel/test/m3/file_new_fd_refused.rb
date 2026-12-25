# a mode the descriptor cannot serve, or a path that is no String, leaves the descriptor open
r, w = IO.pipe
begin; File.new(r.fileno, "w"); rescue SystemCallError => e; p e.class; end
begin; File.new(w.fileno, path: Object.new); rescue TypeError => e; p e.class; end
GC.start
w.write("still"); w.close; p r.read, r.closed?
