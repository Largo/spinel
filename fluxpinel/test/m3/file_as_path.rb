# an open File where a path goes: its to_path, or a question to its descriptor
require "tmpdir"
DIR = Dir.mktmpdir
at_exit { Dir.delete(DIR) }
File.write("#{DIR}/fa.txt", "hello\n"); F = File.open("#{DIR}/fa.txt")
def t(n) = puts("#{n} #{begin; yield.inspect.gsub(DIR, "DIR").gsub(File.basename(DIR), "DIR"); rescue Exception => e; "#{e.class}: #{e.message}"; end}")
%i[size size? zero? empty? file? directory? exist? symlink? pipe? readable? writable? executable? world_readable? owned? basename extname dirname split absolute_path expand_path ftype realpath read readlines binread].each { |m| t(m) { File.send(m, F) } }
t(:mtime) { File.mtime(F) == F.mtime }; t(:atime) { File.atime(F).class }; t(:ctime) { File.ctime(F).class }; t(:stat) { File.stat(F).size }; t(:lstat) { File.lstat(F).size }
t(:identical) { File.identical?(F, "#{DIR}/fa.txt") }; t(:join) { File.join("a", F) }; t(:open) { File.open(F) { |x| x.read } }; t(:fnm) { File.fnmatch?("*.txt", F) }
t(:utime) { File.utime(1, 1, F) }; t(:chmod) { File.chmod(0644, F) }; t(:foreach) { File.foreach(F).to_a }; t(:trunc) { File.truncate(F, 3) }
t(:direx) { Dir.exist?(F) }; t(:new) { File.new(F).path }; t(:ren) { File.rename(F, "#{DIR}/fa2.txt") }; t(:del) { File.delete("#{DIR}/fa2.txt") }
t(:popen) { IO.popen(["echo", "a"]) { |io| File.size?(io) } }; t(:stdin) { File.size($stdout).class }
