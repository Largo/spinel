module Web
  class Driver
    root = File.expand_path("../driver", __FILE__)
    autoload :Client, root + "/client"
    autoload :Hybi, root + "/hybi"
    autoload :Server, root + "/server"

    def self.make = Client.new
    def self.serve = Server.new
    def close = "driver"
  end
end
