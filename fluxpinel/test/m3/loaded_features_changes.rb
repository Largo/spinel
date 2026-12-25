# require reads $LOADED_FEATURES as it is now: an entry taken away loads its
# file again, one put there keeps it from loading, and a file that raised is no
# feature.
require "tmpdir"
Dir.mktmpdir do |dir|
  dir = File.realpath(dir)
  300.times { |i| File.write("#{dir}/f#{i}.rb", "$n = ($n || 0) + 1; GC.start if #{i} % 50 == 0\n") }
  File.write("#{dir}/bad.rb", "raise 'no' unless $ok; $n += 100\n")
  File.write("#{dir}/me.rb", "p require('me')\n")
  $LOAD_PATH.unshift dir
  2.times { 300.times { |i| require "f#{i}" } }
  p $n
  $LOADED_FEATURES.delete("#{dir}/f7.rb")
  p require("f7"), require("f7"), $n
  $LOADED_FEATURES << "#{dir}/ghost.rb"
  p require("ghost")
  $LOADED_FEATURES.pop
  begin
    require "ghost"
  rescue LoadError
    puts "gone"
  end
  begin
    require "bad"
  rescue => e
    puts e.message
  end
  $ok = true
  p require("bad"), require("bad"), $n
  p require("me"), require("#{dir}/f4.rb")
  $LOADED_FEATURES.reject! { |f| f.include?("/f1") }
  p require("f1"), require("f2"), $n
end
