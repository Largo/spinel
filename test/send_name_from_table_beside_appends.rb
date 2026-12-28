# A name read out of a table of Symbols is one of those, whatever else the
# program appends or stores: `buffer << "$" << "#{n}"` writes into buffer, and
# nothing into a frozen table.
module Dump
  module_function

  TYPES = { String => :dump_string, Symbol => :dump_symbol, Integer => :dump_numeric }.freeze
  LINES = ["0\n", "1\n"].freeze

  def dump_any(object, buffer)
    method = TYPES.fetch(object.class) { |k| raise TypeError, "no dump of #{k}" }
    send(method, object, buffer)
  end

  def dump_numeric(numeric, buffer)
    dump_string(numeric.to_s, buffer)
  end

  def dump_string(string, buffer)
    size = string.bytesize
    buffer << "$" << (LINES[size] || "#{size}\n") << string
  end

  def dump_symbol(symbol, buffer)
    dump_string(symbol.to_s, buffer)
  end
end

p Dump.dump_any("a", +"")
p Dump.dump_any(:abc, +"")
p Dump.dump_any(1234, +"-")
begin
  Dump.dump_any(1.5, +"")
rescue TypeError => e
  p e.message
end

# A table that is not frozen takes the names a chain of appends stores.
class Hooks
  def initialize
    @list = [:on_open]
    @log = +""
  end

  def add(*events)
    events.each { |e| @list << :"on_#{e}" << :on_done }
    self
  end

  def on_open = @log << "open "
  def on_data = @log << "data "
  def on_done = @log << "done "

  def run(i)
    name = @list[i]
    send(name)
  end

  def names = @list
end
hooks = Hooks.new.add("data", "open")
p hooks.names
hooks.names.each_index { |i| hooks.run(i) }
p hooks.run(1)
