require_relative "fd_sets"

# sets of file descriptors past FD_SETSIZE, and waits on them
p FdSets.sets
reader, writer = IO.pipe
r = reader.fileno
w = writer.fileno
[true, false].each { |threads| p FdSets.ready(r, w, threads) }
p FdSets.wait_for(r, FdSets::READ, 1) == 0
p FdSets.wait_for(w, FdSets::WRITE, 1) == FdSets::WRITE
writer.write("x")
writer.flush
[true, false].each { |threads| p FdSets.ready(r, w, threads) }
p FdSets.wait_for(r, FdSets::READ, 1000) == FdSets::READ
p FdSets.wait_for(r, FdSets::READ, nil) == FdSets::READ
p FdSets.wait_plain(r, w) == [FdSets::READ, FdSets::WRITE]
reader.read(1)
writer.close
p FdSets.wait_for(r, FdSets::READ, 1000) == FdSets::READ
reader.close
begin
  FdSets.wait_for(r, FdSets::READ, 1)
rescue SystemCallError => e
  p e.class, e.message
end
