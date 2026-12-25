require "bundler"
# (outside a bundle there is nothing to set up, as with Bundler)
begin
  Bundler.default_gemfile
rescue Bundler::GemfileNotFound
else
  Bundler.setup
end
