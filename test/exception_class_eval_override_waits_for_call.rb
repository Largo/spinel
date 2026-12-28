# A class_eval in a method that gives an exception class a method: until the method runs, `message` and `to_s` are the
# builtin ones, and a name the class did not have is missing, for respond_to? too. The other class_eval calls here never
# run, so nothing they name changes.
def patch
  StandardError.class_eval do
    def message = "patched(#{super})"
    def code = 1
    def to_h = { k: code, first: first }
    def first = [:first, code]
    def report(a = 1) = [a, label, message]
    def label = "base"
  end
end
def patch_text
  ArgumentError.class_eval do
    def to_s = "text"
  end
end
def never
  Exception.class_eval do
    def message = "never"
    def to_s = "never"
    def full_message(*) = "never"
    def backtrace = ["never"]
    def ==(o) = true
    def unused = 1
  end
  StandardError.class_eval do
    def backtrace = ["never"]
  end
end
class Own < StandardError
  def label = "own"
end
class Loud < StandardError
  def message = "loud<#{super}>"
end
def try
  yield
rescue NoMethodError => e
  puts e.message
end
def show(e)
  p [e.class, e.message, e.to_s, e.inspect, "#{e}"]
  p [e.respond_to?(:message), e.respond_to?(:code), e.respond_to?(:to_h), e.respond_to?(:first), e.respond_to?(:unused)]
  try { p e.to_h }
  try { p e.code }
  try { p e.first }
  try { p e.report }
  p e == 1, e.backtrace == ["never"]
end
def all
  [-> { raise "a" }, -> { Integer("zz") }, -> { [1].fetch(9) }, -> { raise Own, "o" }, -> { raise Loud }].each do |c|
    c.call
  rescue => e
    show(e)
  end
  begin
    raise ArgumentError
  rescue ArgumentError => e
    puts e.message, e.to_s
  end
  show(Interrupt.new("i"))
  p [[1, 2].first, { a: 1 }.to_h]
end
never if ARGV[0]
all
puts "--"
patch
all
puts "--"
patch_text
all
