module Library
  module Ext
    NAMES = %w[run stop].map { |name| name.to_sym }
    puts "loaded #{NAMES}"
    class Engine
      def run = "extension"
    end
  end
end
