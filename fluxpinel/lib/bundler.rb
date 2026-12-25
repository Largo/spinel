# A small Bundler for Fluxpinel. Fluxpinel has no RubyGems: `require`
# finds the newest version of a gem in GEM_HOME and GEM_PATH by itself.
# So `require "bundler/setup"` has nothing to set up, and
# `Bundler.require` reads the Gemfile only for the names of the gems and
# their groups, and requires each one. `Bundler.setup` puts a gem before a
# package of spinel of the same name, and takes the version of
# Gemfile.lock where two are installed. It resolves nothing and reports
# no missing gem.
module Bundler
  class GemfileNotFound < StandardError; end
  class GemNotFound < StandardError; end

  VERSION = "2.6.0"

  # The environment before Bundler changed it. This one changes nothing.
  ORIGINAL_ENV = ENV.to_h

  Dependency = Struct.new(:name, :groups, :autorequire, :platforms)

  # The methods of a Gemfile.
  class Dsl
    attr_reader :dependencies

    def initialize
      @dependencies = []
      @groups = []
      @platforms = []
    end

    def eval_gemfile(path)
      instance_eval(File.read(path), path.to_s, 1)
      self
    end

    def gem(name, *args)
      opts = args.last.is_a?(Hash) ? args.last : {}
      groups = @groups + Array(opts[:group]) + Array(opts[:groups])
      groups = [:default] if groups.empty?
      platforms = @platforms + Array(opts[:platform]) + Array(opts[:platforms])
      req = opts.key?(:require) ? opts[:require] : true
      @dependencies << Dependency.new(name.to_s, groups.map(&:to_sym), req, platforms.map(&:to_sym))
    end

    def group(*names, **_opts)
      old = @groups
      @groups = old + names
      yield
    ensure
      @groups = old
    end

    def platforms(*names)
      old = @platforms
      @platforms = old + names
      yield
    ensure
      @platforms = old
    end
    alias platform platforms

    def source(*_args)
      yield if block_given?
    end

    def git(*_args)
      yield if block_given?
    end
    alias github git
    alias path git

    def install_if(*_args)
      yield if block_given?
    end

    def env(*_args)
      yield if block_given?
    end

    def ruby(*_args); end
    def git_source(*_args); end
    def gemspec(*_args); end
    def plugin(*_args); end
  end

  # The platforms of a Gemfile that name this interpreter. Fluxpinel is
  # not MRI, so `platforms: :mri` (the debug gem) is left out.
  RUBY_PLATFORMS = [:ruby].freeze

  class << self
    def default_gemfile
      path = ENV["BUNDLE_GEMFILE"]
      return path if path && !path.empty?
      dir = Dir.pwd
      loop do
        file = File.join(dir, "Gemfile")
        return file if File.file?(file)
        parent = File.dirname(dir)
        raise GemfileNotFound, "Could not locate Gemfile" if parent == dir
        dir = parent
      end
    end

    def root
      File.dirname(default_gemfile)
    end

    def definition
      @definition ||= Dsl.new.eval_gemfile(default_gemfile)
    end

    # Gems whose C part spinel has itself: the package of spinel stays
    # the one a require finds, whatever the Gemfile says.
    BUILTIN_GEMS = %w[
      bigdecimal cgi date digest erb etc fcntl ffi fiddle io-console json nokogiri openssl pathname
      prism psych pty racc sqlite3 stringio strscan syslog zlib
    ].freeze

    # `require` finds a gem by itself, in its newest version and after
    # the packages of spinel. Two cases need a lib directory at the front
    # of $LOAD_PATH: a gem the Gemfile names that spinel has a package for
    # (csv), so that the gem wins as under Bundler, and a gem that
    # Gemfile.lock holds at a version that is not the newest one installed.
    def setup(*_groups)
      return self if @setup
      @setup = true
      dirs = []
      definition.dependencies.each do |dep|
        next if BUILTIN_GEMS.include?(dep.name)
        next unless dep.platforms.empty? || !(dep.platforms & RUBY_PLATFORMS).empty?
        versions = installed(dep.name)
        next if versions.empty?
        dir = versions.find { |v| v[0] == locked_versions[dep.name] } || versions.first
        dirs << dir[1] unless dir[2]
      end
      excluded = definition.dependencies.group_by(&:name).select do |_name, deps|
        deps.none? { |dep| dep.platforms.empty? || !(dep.platforms & RUBY_PLATFORMS).empty? }
      end
      locked_versions.each do |name, version|
        next if BUILTIN_GEMS.include?(name) || excluded.key?(name)
        versions = installed(name)
        next if versions.empty? || versions.first[0] == version
        dir = versions.find { |v| v[0] == version }
        dirs << dir[1] if dir
      end
      dirs.uniq!
      $LOAD_PATH.reject! { |dir| dirs.include?(dir) }
      $LOAD_PATH.unshift(*dirs)
      self
    end

    # The versions of Gemfile.lock by the name of the gem, or none with
    # no such file.
    def locked_versions
      @locked_versions ||= begin
        lock = "#{default_gemfile}.lock"
        versions = {}
        if File.file?(lock)
          File.foreach(lock) do |line|
            versions[$1] = $2 if line =~ /\A {4}(\S+) \(([^-)\s]+)[^)]*\)\s*\z/
          end
        end
        versions
      end
    end

    # The installed versions of a gem, the newest first: the version, the
    # lib directory, and whether the gem has a C extension.
    def installed(name)
      found = []
      Gem.path.each do |root|
        Dir.glob("#{root}/gems/#{name}-[0-9]*").each do |dir|
          version = File.basename(dir)[(name.length + 1)..][/\A[0-9][0-9A-Za-z.]*/]
          next unless File.directory?("#{dir}/lib")
          found << [version, "#{dir}/lib", File.directory?("#{dir}/ext")]
        end
      end
      found.sort { |a, b| Gem::Version.new(b[0]) <=> Gem::Version.new(a[0]) }
    end

    def require(*groups)
      groups = groups.map(&:to_sym)
      groups = [:default] if groups.empty?
      setup
      definition.dependencies.each do |dep|
        next if (dep.groups & groups).empty?
        next unless dep.platforms.empty? || !(dep.platforms & RUBY_PLATFORMS).empty?
        case dep.autorequire
        when false, nil
          next
        when true
          # A gem with no file of its name is left alone, as in Bundler;
          # a LoadError of a file that the gem requires is the caller's.
          begin
            Kernel.require dep.name
          rescue LoadError => e
            raise unless missing?(e, dep.name)
            if dep.name.include?("-")
              nested = dep.name.tr("-", "/")
              begin
                Kernel.require nested
              rescue LoadError => e
                raise unless missing?(e, nested)
              end
            end
          end
        else
          Array(dep.autorequire).each { |file| Kernel.require file }
        end
      end
      nil
    end

    # Whether e says that the file `name` itself is not there.
    def missing?(e, name)
      path = e.respond_to?(:path) ? e.path : nil
      path ? path == name : e.message.end_with?("-- #{name}")
    end

    def with_unbundled_env
      yield
    end
    alias with_original_env with_unbundled_env
    alias with_clean_env with_unbundled_env

    def unbundled_env
      ENV.to_h
    end
    alias original_env unbundled_env

    def environment
      self
    end

    def locked_gems
      nil
    end
  end
end
