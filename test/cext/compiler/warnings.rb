require "stringio"
require_relative "warnings"

# what goes to $stderr, without the place CRuby puts ahead of it
def caught
  $stderr = StringIO.new
  answer = yield
  text = $stderr.string
  $stderr = STDERR
  p answer, text.gsub(/^\S+:\d+: /, "")
end

caught { CextWarnings.plain("grün") }
caught { CextWarnings.value("two") }
caught { CextWarnings.value(["a", nil]) }
caught { CextWarnings.verbose }
caught { CextWarnings.category(1) }
Warning[:deprecated] = true
Warning[:experimental] = false
caught { CextWarnings.category(2) }
$VERBOSE = nil
caught { CextWarnings.plain("not said") }
$VERBOSE = false
caught { CextWarnings.plain("said") }
begin
  CextWarnings.plain(1)
rescue TypeError => e
  puts e.message
end
