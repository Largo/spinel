require "bigdecimal"
require "date"
require "stringio"
require "strscan"
require_relative "library_values"

class Named
  attr_reader :name
  def initialize(name)
    @name = name
  end
end
class Day < Date; end
[Date.new(2024, 2, 29), DateTime.new(2024, 2, 29, 1), Day.new(2024, 3, 1), BigDecimal("1.5"), StringIO.new("x"), StringScanner.new("x"),
 Named.new("n"), Date, (1..2), Struct.new(:a).new(1)].each { |v| p CextLibraryValues.type_of(v) }
p CextLibraryValues.decimal("12.50") == BigDecimal("12.5"), CextLibraryValues.decimal("3").class
n = Named.new("one")
p CextLibraryValues.again(n, "two").name, n.name
backwards = Class.new do
  def compare(a, b) = b <=> a
end
p CextLibraryValues.order(backwards.new, 1, 2)
