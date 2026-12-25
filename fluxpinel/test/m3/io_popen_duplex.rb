# IO.popen with a mode of both sides
IO.popen("cat","r+"){|io| io.puts "hi"; io.close_write; p io.read}; p $?.exitstatus
io = IO.popen(["tr","a-z","A-Z"], "r+b"); io.write "abc"; io.close_write; p io.read, io.pid.class; io.close; p $?.success?, io.closed?
IO.popen("cat", "w+") { |f| f << "x\ny\n"; f.close_write; p f.gets, f.each_line.to_a }
begin; IO.popen("cat", "r+", in: "/dev/null"); rescue ArgumentError => e; p e.class; end
begin; IO.popen(["/nonexistent_cmd"], "r+"); rescue Errno::ENOENT => e; p e.class; end
IO.popen("exit 3", "r+") { }; p $?.exitstatus
