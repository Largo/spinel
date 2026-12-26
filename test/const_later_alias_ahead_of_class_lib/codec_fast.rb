module Codec
  module Fast
    class Reader
      def initialize(text, opts = nil) = @text = text
      def read = "fast #{@text}"
    end
    class State
      def self.make = "fast state"
    end
  end
  State = ::Codec::Fast::State unless defined?(::Codec::State)
  begin
    send(:remove_const, :Reader)
  rescue
  end
  Reader = ::Codec::Fast::Reader unless defined?(::Codec::Reader)
end
