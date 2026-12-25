require_relative 'const_names'

module ConstNamesMixed
  MIXED = 1
end
class ConstNamesBase
  BASE = 2
  SHADOWED = 3
end
class ConstNamesOwn < ConstNamesBase
  include ConstNamesMixed
  class Inner; end
  LIMIT = 4
  SHADOWED = 5
end
p ConstNames.found
%w[Inner LIMIT SHADOWED BASE MIXED String ConstNamesOwn NEVER].each do |name|
  p [name, [ConstNamesOwn, ConstNamesBase, ConstNamesMixed, Object].map { |outer| ConstNames.inner(outer, name) }]
end
