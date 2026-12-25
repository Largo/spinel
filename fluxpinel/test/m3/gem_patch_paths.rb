# a patch for a gem file (lib/fluxpinel/patches) runs after the file of the
# gem, installed as NAME-VERSION, and not after a file of a program that
# ends in the same path
require "tmpdir"
Dir.mktmpdir do |dir|
  app = "#{dir}/nio4r-app/app/nio"
  gem = "#{dir}/gems/concurrent-ruby-9.9.9/lib/concurrent-ruby/concurrent/utility"
  other = "#{dir}/concurrent-ruby-notes/lib/concurrent-ruby/concurrent/utility"
  [app, gem, other].each do |d|
    parent = d
    missing = []
    until File.directory?(parent)
      missing.unshift(parent)
      parent = File.dirname(parent)
    end
    missing.each { |m| Dir.mkdir(m) }
  end
  File.write("#{app}/selector.rb", "class NIO; end\n")
  source = "module Concurrent; module Utility; module EngineDetector\n" \
           "  def on_cruby?; RUBY_ENGINE == 'ruby'; end\nend; end; end\n"
  File.write("#{other}/engine.rb", source)
  File.write("#{gem}/engine.rb", source)
  p require("#{app}/selector.rb")
  p NIO.class
  detector = Object.new
  p require("#{other}/engine.rb")
  detector.extend(Concurrent::Utility::EngineDetector)
  p detector.on_cruby? == (RUBY_ENGINE == "ruby")
  p require("#{gem}/engine.rb")
  p detector.on_cruby?
end
