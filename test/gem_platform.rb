# Gem::Platform.local names the platform of the program
pl = Gem::Platform.local
puts pl.to_s == RUBY_PLATFORM || pl.to_s.start_with?(pl.cpu.to_s)
m = Gem::Platform.new("arm64-darwin-23")
p m.cpu, m.os, m.to_s
p m == Gem::Platform.new("arm64-darwin-23"), m == Gem::Platform.new("x86_64-linux")
p Gem::Platform::RUBY
