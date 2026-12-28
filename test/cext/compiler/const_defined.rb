# frozen_string_literal: true
module CextDefinedOuter
  def self.ruby_side = :ruby
end
require_relative 'const_defined'

p CextDefinedOuter.answer
p CextDefinedOuter.ruby_side
p CextDefinedOuter::STRING_DEFINED
p CextDefinedOuter::MISSING_DEFINED
p CextDefinedOuter::INNER_BEFORE
p CextDefinedOuter::INNER_AFTER
p CextDefinedOuter::Inner.superclass
p CextDefinedOuter::LIMIT_BEFORE
p CextDefinedOuter::LIMIT
p CextDefinedOuter::LIMIT_AFTER
p CEXT_TOP_LIMIT
p CextDefinedOuter::TOP_LIMIT_AFTER
p CextDefinedOuter::LIMIT_READ
p CextDefinedOuter::TOP_LIMIT_READ

begin
  CextDefinedOuter.fail_with("not UTF-8")
rescue Encoding::CompatibilityError => e
  p e.class, e.message
end
p CextDefinedOuter.nested
begin
  CextDefinedOuter.missing
rescue NameError => e
  p e.class
end
