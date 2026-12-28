require_relative "api_errors"
E = ApiErrors

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue Exception => e
  puts "#{name}: #{e.class}: #{e.message}"
end
class Own < StandardError
  def initialize(m = "own default") = super("<#{m}>")
end
class Turned
  def exception(*a) = Own.new("turned #{a.inspect}")
end

try("exc_new_str") { [E.exc_new_str(ArgumentError, "a"), E.exc_new_str(Own, "b")] }
try("exc_new_str type") { E.exc_new_str(ArgumentError, 5) }
try("exc_new") { [E.exc_new(IOError, "a\0b"), E.exc_new_cstr(KeyError)] }
try("enc_raise") { E.enc_raise(ArgumentError, 5) }
begin
  E.enc_raise(Own, 6)
rescue Own => e
  p e.message, e.message.encoding
end
# (CRuby's message names the method that runs)
[-> { E.notimplement }, -> { E.missing_here }].each do |unimplemented|
  unimplemented.call
rescue NotImplementedError => e
  p e.message[/function is unimplemented on this machine\z/]
end
begin
  E.name_error
rescue NameError => e
  p e.class, e.message, e.name
end
try("loaderror") { E.loaderror }
try("eof") { E.eof_error }
try("memerror") { E.memerror }
[[2, "a/file"], [2, nil], [13, ""]].each do |n, msg|
  try("syserr_fail #{n}") { E.syserr_fail(n, msg) }
  try("syserr_fail_str #{n}") { E.syserr_fail_str(n, msg) }
  try("syserr_new #{n}") { e = E.syserr_new(n, msg); [e, e.errno, e.class] }
  try("syserr_new_str #{n}") { E.syserr_new_str(n, msg) }
end
try("sys_fail") { E.sys_fail("where") }
try("sys_fail nil") { E.sys_fail(nil) }
try("sys_fail_str") { E.sys_fail_str("what") }
try("sys_fail_str nil") { E.sys_fail_str(nil) }
begin
  E.exit(3)
rescue SystemExit => e
  p e.status, e.success?, e.message
end
try("make none") { E.make_exception }
try("make nil") { E.make_exception(nil) }
try("make String") { E.make_exception("text") }
try("make class") { [E.make_exception(KeyError), E.make_exception(Own), E.make_exception(Own, "given")] }
try("make instance") { [E.make_exception(Own.new("x")), E.make_exception(ArgumentError.new("y"), "z")] }
try("make other") { [E.make_exception(Turned.new), E.make_exception(Turned.new, 5)] }
try("make backtrace") { e = E.make_exception(KeyError, "k", ["one", "two"]); [e, e.backtrace] }
try("make wrong") { E.make_exception(5) }
try("make wrong class") { E.make_exception(String) }
try("make too many") { E.make_exception(KeyError, "k", ["one"], 4) }
try("backtrace") { E.make_backtrace }
try("errinfo") { [E.errinfo(ArgumentError), E.errinfo(IOError), E.bug_free_errinfo] }
try("rescue2") { [E.rescue2(ArgumentError), E.rescue2(KeyError)] }
try("rescue2 other") { E.rescue2(IOError) }
