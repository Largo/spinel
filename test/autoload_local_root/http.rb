module Web
  module HTTP
    root = File.expand_path("../http", __FILE__)
    autoload :Headers, root + "/headers"
    autoload :Request, root + "/request"

    def self.normalize(name) = name.downcase
  end
end
