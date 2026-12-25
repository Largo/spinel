# Gem.dir and Gem.default_dir, and IO.console_size of io/console/size.
p Gem.dir.class, Gem.default_dir.class, Gem.path.include?(Gem.default_dir)
ENV["GEM_HOME"] = "/some/where"
Gem.clear_paths if Gem.respond_to?(:clear_paths)
p Gem.dir
require "io/console/size"
ENV["LINES"] = "40"
ENV["COLUMNS"] = nil
p IO.default_console_size, IO.console_size.size
