# A small Bundler for Fluxpinel. Fluxpinel has no RubyGems: `require`
# finds the newest version of a gem in GEM_HOME and GEM_PATH by itself.
# So `require "bundler/setup"` has nothing to set up, and
# `Bundler.require` reads the Gemfile only for the names of the gems and
# their groups, and requires each one. It does not read Gemfile.lock and
# does not check a version.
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

    def setup(*_groups)
      self
    end

    def require(*groups)
      groups = groups.map(&:to_sym)
      groups = [:default] if groups.empty?
      groups |= [:default]
      definition.dependencies.each do |dep|
        next if (dep.groups & groups).empty?
        next unless dep.platforms.empty? || !(dep.platforms & RUBY_PLATFORMS).empty?
        case dep.autorequire
        when false, nil
          next
        when true
          begin
            Kernel.require dep.name
          rescue LoadError
            begin
              Kernel.require dep.name.tr("-", "/")
            rescue LoadError
              nil
            end
          end
        else
          Array(dep.autorequire).each { |file| Kernel.require file }
        end
      end
      nil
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
