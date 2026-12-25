module Hashes
  module Alias32
    def self.included(base)
      base.send(:extend, base)
      class << base
        alias str_hash native_hash
      end
    end
  end
end
