# gem: posix-spawn 0.3.15
require "posix-spawn"
require "tmpdir"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
# the exit status of a spawned command
def status_of(*args)
  pid = POSIX::Spawn.spawn(*args)
  raise "no pid" unless pid.is_a?(Integer) && pid > 0
  Process.wait(pid) == pid && $?.exitstatus
end
# what a command wrote to the pipe it was given
def read_from(*args)
  rd, wr = IO.pipe
  pid = POSIX::Spawn.spawn(*args, yield(rd, wr))
  wr.close
  out = rd.read
  Process.wait(pid)
  [out, $?.exitstatus]
ensure
  rd.close
end

$stdout.sync = true
ENV["PSPAWN"] = "parent"
try("version") { [POSIX::Spawn::VERSION, POSIX::Spawn.respond_to?(:_pspawn), POSIX::Spawn.respond_to?(:pspawn)] }
try("simple") { status_of("true") }
try("arguments") { [status_of("true", "with", "some stuff"), status_of("sh", "-c", "exit 7")] }
try("shell") { status_of("true && exit 13") }
try("argv0") { status_of(["sh", "other"], "-c", "test \"$0\" = other") }
try("inherited") { status_of("test \"$PSPAWN\" = parent") }
try("set") { status_of({"PSPAWN" => "child", "PSNEW" => "a b"}, "test \"$PSPAWN$PSNEW\" = \"childa b\"") }
try("unset") { status_of({"PSPAWN" => nil}, "test -z \"$PSPAWN\"") }
try("clean") { status_of({"TEMP" => "child"}, "test -z \"$PSPAWN\" && test \"$TEMP\" = child", unsetenv_others: true) }
try("env option") { status_of("test \"$PSPAWN\" = option", env: {"PSPAWN" => "option"}) }
try("empty env") { status_of({}, "test \"$PSPAWN\" = parent") }
try("env type") { status_of({"A" => 1}, "true") }
try("env key type") { status_of({a: "1"}, "true") }
try("parent") { ENV["PSPAWN"] }

try("no such program") { status_of("/no/such/program") }
try("no such program after chdir") { status_of("/no/such/program", chdir: "/") }
try("argv shape") { status_of(["echo", "b", "c"]) }
try("argument type") { status_of("echo", 5) }
try("unknown option") { status_of("true", oops: "blaahh") }
try("pgroup type") { status_of("true", pgroup: "x") }

try("out") { read_from("echo", "hello world") { |rd, wr| {out: wr, rd => :close} } }
try("numbers") { read_from("echo", "hello world") { |rd, wr| {1 => wr.fileno, rd.fileno => :close} } }
try("both") { read_from("echo out; echo err 1>&2") { |rd, wr| {err: wr, out: wr, rd => :close} } }
try("list of keys") { read_from("echo out; echo err 1>&2") { |rd, wr| {[:out, :err] => wr, rd => :close} } }
try("IO objects") { read_from("echo", "io") { |rd, wr| {STDOUT => wr, rd => :close} } }
try("err to out") { status_of("exec 2>&1", err: :out) }
try("closed") { [status_of("true 2>/dev/null 9<&0 || exit 1", in: :close), status_of("true 9<&0", STDIN => :close, STDERR => "/dev/null")] }
try("closing no fd") { status_of("true", 250 => :close) }
class Wrapped
  def initialize(io) = @io = io
  def to_io = @io
end
try("to_io") { read_from("echo", "wrapped") { |rd, wr| {out: Wrapped.new(wr), rd => :close} } }

Dir.mktmpdir do |dir|
  file = File.join(dir, "file")
  try("to a file") { [status_of("echo", "to file", out: file), File.read(file)] }
  try("append") { 3.times { status_of("echo", "more", STDOUT => [file, "a"]) }; File.read(file) }
  try("mode") { [status_of("echo", "x", 1 => [file, File::WRONLY | File::TRUNC, 0600]), File.read(file)] }
  try("from a file") { File.write(file, "input"); [status_of("test \"$(cat)\" = input", in: file), status_of("test \"$(cat)\" = input", 0 => [file])] }
  try("chdir") { File.write(file, "x"); here = Dir.pwd; [status_of("test -f file", chdir: dir), Dir.pwd == here] }
  try("chdir nowhere") { begin; status_of("true", chdir: "#{dir}/none"); rescue SystemCallError => e; [e.class, e.errno] end }
end
try("pgroup") { [true, 0, nil].map { |g| read_from("ps -o pgid= -p $$; echo $$") { |rd, wr| {out: wr, rd => :close, pgroup: g} }.first.split.uniq.size } }

try("fspawn") { pid = POSIX::Spawn.fspawn("exit 3"); Process.wait(pid); $?.exitstatus }
try("system") { [POSIX::Spawn.system("true"), POSIX::Spawn.system("false"), POSIX::Spawn.system("/no/such/program")] }
try("backtick") { [POSIX::Spawn.`("echo a b"), $?.exitstatus, POSIX::Spawn.`("printf x; exit 4"), $?.exitstatus] }
try("popen4") do
  pid, i, o, e = POSIX::Spawn.popen4("echo out; echo err >&2; exit 5")
  r = [o.read, e.read]
  [i, o, e].each { |io| io.close }
  Process.wait(pid)
  [r, $?.exitstatus]
end

# Child.new fails in a compiled program: Child appends to '' literals, which are frozen there.
try("child build") { c = POSIX::Spawn::Child.build("echo", "later"); [c.out, c.err, c.pid, c.success?] }
try("child of nothing") { POSIX::Spawn::Child.new("/no/such/program") }
class Included
  include POSIX::Spawn
  def run = `echo included`
end
try("included") { Included.new.run }
try("many") { (0...30).map { |i| status_of("exit #{i % 5}") }.sum }
