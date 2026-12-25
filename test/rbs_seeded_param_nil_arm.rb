# An argument whose class a declared parameter does not take is a TypeError
# where the call runs; a nil it holds then is still that parameter's nil.
module Words
  #: (String?) -> String
  def self.label(value) = value.nil? ? "no word" : "word #{value}"
end

module Tables
  #: (Hash[Symbol, String]?) -> String
  def self.label(value) = value.nil? ? "no table" : "table #{value[:a]}"
end

class Page
  def initialize(n)
    @below = "recent" if n > 5
  end

  def show(mod) = mod.label(@below)
end

[Words, Tables].each { |m| puts Page.new(1).show(m) }
puts Page.new(9).show(Words)
puts Tables.label({ a: "q" })
