# The paths of several autoloads built on one local: by +, in a namespace that
# an autoload opens itself, and by File.join. A registration whose path is known
# calls nothing, so Client's file waits for the ones after it, though a later
# file's define_method in a word loop may stand for any name.
require_relative "autoload_local_root/driver"
module Web
  autoload :HTTP, File.expand_path("../autoload_local_root/http", __FILE__)
end
dir = File.expand_path("../autoload_local_root", __FILE__)
autoload :One, File.join(dir, "one")
autoload :Two, File.join(dir, "two")
here = File.expand_path("..", __FILE__)
autoload :Three, here + "/autoload_local_root/three"

p Web::HTTP::Request.new.header("Host")
p Two.new.go + One.new.go
p Web::Driver.make.go, Web::Driver.serve.close, Web::Driver.serve.go
p Three.new.go
