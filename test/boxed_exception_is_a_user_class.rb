# is_a? / instance_of? on a program exception handed on boxed (a rescued
# `=> e` passed to a method that also takes other values) answer by its class:
# the test read only the program class ids, and the exception is boxed as the
# builtin Exception, so `e = IErr.new unless e.is_a?(LErr)` replaced an LErr.
class LErr < StandardError; end
class IErr < LErr; end
class Other < StandardError; end
def handle(e)
  e = IErr.new("internal") unless e.is_a?(LErr)
  e
end
def go(k)
  raise k, "m"
rescue StandardError => e
  handle(e)
end
p go(LErr).message, go(IErr).message, go(Other).message, go(ArgumentError).message
def kinds(e) = [e.is_a?(LErr), e.is_a?(IErr), e.instance_of?(LErr), LErr === e, e.is_a?(StandardError)]
begin; raise IErr, "x"; rescue => e; p kinds(e); end
begin; raise Other, "x"; rescue => e; p kinds(e); end
p kinds(IErr.new("y"))
