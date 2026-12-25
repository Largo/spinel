# load looks in $LOAD_PATH, then in the current directory; it adds no extension
require "tmpdir"
Dir.mktmpdir do |dir|
  dir = File.realpath(dir)
  Dir.mkdir("#{dir}/lib")
  Dir.mkdir("#{dir}/lib/part")
  File.write("#{dir}/lib/part/one.rb", "puts \"lib \#{__FILE__.delete_prefix($dir)}\"\n")
  File.write("#{dir}/two.rb", "puts 'cwd two'\n")
  File.write("#{dir}/lib/two.rb", "puts 'lib two'\n")
  $dir = dir
  $LOAD_PATH.unshift("#{dir}/lib")
  Dir.chdir(dir) do
    p load("part/one.rb")
    p load("part/one.rb", true)
    load "two.rb"
    load "./two.rb"
    begin
      load "part/one"
    rescue LoadError => e
      puts e.message
    end
    $LOAD_PATH.shift
    load "two.rb"
  end
end
