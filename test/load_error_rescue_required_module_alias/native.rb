require_relative "aliaser"

module Hashes
  module Native32
    def native_hash(text) = text.sum * 31
    include Hashes::Alias32
  end
end
