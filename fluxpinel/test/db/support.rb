# support.rb -- what the programs of test/db share: the settings of the
# server from the environment, and an output that is the same in each
# version of Ruby.

module DBTest
  HOST = ENV.fetch("FX_DB_HOST", "127.0.0.1")
  USER = ENV.fetch("FX_DB_USER", "fluxpinel")
  PASSWORD = ENV.fetch("FX_DB_PASSWORD", "fluxpinel")
  NAME = ENV.fetch("FX_DB_NAME", "fluxpinel_test")
  PG_PORT = ENV.fetch("FX_PG_PORT", "5432").to_i
  MYSQL_PORT = ENV.fetch("FX_MYSQL_PORT", "3306").to_i

  module_function

  def skip(reason)
    puts "skip: #{reason.to_s.lines.first.to_s.chomp}"
    exit
  end

  def text(value)
    case value
    when Hash then "{" + value.map { |k, v| "#{text(k)} => #{text(v)}" }.join(", ") + "}"
    when Array then "[" + value.map { |v| text(v) }.join(", ") + "]"
    when String
      shown = value.bytesize > 60 ? "#{value.bytesize} bytes" : value.b.inspect
      "#{shown} (#{value.encoding == Encoding::BINARY ? 'binary' : value.encoding})"
    when Time then value.strftime("%Y-%m-%d %H:%M:%S.%6N %z")
    when Date then value.strftime("%Y-%m-%d")
    when Float then value.to_s
    when BigDecimal then value.to_s("F")
    else value.inspect
    end
  end
end

def show(*values)
  values.each { |value| puts DBTest.text(value) }
end

# The message of the error that the block raises
def error
  yield
  puts "no error"
rescue StandardError => e
  puts "#{e.class}: #{e.message.lines.first.to_s.chomp[0, 90]}"
end
