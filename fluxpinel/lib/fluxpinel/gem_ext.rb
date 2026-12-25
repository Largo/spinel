# gem_ext.rb -- where a gem that is being required has its files, for a
# stand-in whose ffi_source includes the C of the gem.

module Fluxpinel
  # The directory `below` in the gem `name`: beside a directory of the load
  # path, or in the gem directories.
  def self.gem_dir(name, below)
    dirs = $LOAD_PATH.map { |dir| File.expand_path("../#{below}", dir) if File.basename(File.dirname(dir)).start_with?("#{name}-") }.compact
    dirs += Gem.path.flat_map { |dir| Dir.glob("#{dir}/gems/#{name}-[0-9]*/#{below}").sort.reverse } if defined?(Gem)
    dirs.find { |dir| File.directory?(dir) } || raise(LoadError, "cannot find #{below} of the gem #{name}")
  end
end
