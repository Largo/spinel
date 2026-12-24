# Gem::Platform and Gem.user_home, and the parts of rubygems by require
p require("rubygems/version"), require("rubygems/requirement"), require("rubygems/platform")
p Gem.user_home == Dir.home
p Gem::Platform::RUBY, Gem::Platform.new("ruby"), Gem::Platform.new(nil)
pf = Gem::Platform.new("arm64-darwin-23")
p pf.cpu, pf.os, pf.version, pf.to_s
p Gem::Platform.new("x86_64-linux").to_s
p Gem::Platform.new("x86_64-linux") == Gem::Platform.new("x86_64-linux")
p Gem::Platform.new("x86_64-linux") === Gem::Platform.new("arm64-darwin")
p Gem::Platform.local.is_a?(Gem::Platform), Gem::Platform.local.os == Gem::Platform.new(RUBY_PLATFORM).os
