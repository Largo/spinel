module Web
  module HTTP
    module Headers
      def header(name) = [HTTP.normalize(name), self.class.name]
    end
  end
end
