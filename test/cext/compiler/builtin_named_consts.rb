module BuiltinNamedConsts
  class SyntaxError < StandardError; end
  class Range; end
  LIMIT = 2.5
end
require_relative "builtin_named_consts"

begin
  BuiltinNamedConsts.fail("text")
rescue => e
  p e.class, e.message
end
p BuiltinNamedConsts.of(BuiltinNamedConsts), BuiltinNamedConsts.of(Object)
p BuiltinNamedConsts.values, BuiltinNamedConsts.values[0].equal?(Encoding::UTF_8)
