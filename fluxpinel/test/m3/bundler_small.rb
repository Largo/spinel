# The small Bundler of Fluxpinel: Bundler.require reads the names and the
# groups of a Gemfile and requires each gem
require "tmpdir"
Dir.mktmpdir do |dir|
  File.write("#{dir}/Gemfile", <<~G)
    source "https://rubygems.org"
    ruby ">= 3.0"
    gem "fx_one", "~> 1.0"
    gem "fx-two", ">= 1"
    gem "fx_never", require: false
    gem "fx_named", require: "fx_other"
    gem "fx_mri", platforms: %i[ mri windows ]
    gem "fx_missing"
    gem "csv"
    gem "fx_locked"
    gem "fx_str", "require" => false
    gem "fx_ver"
    group :development, :test do
      gem "fx_dev"
    end
    group :production do
      gem "fx_prod"
    end
  G
  Dir.mkdir("#{dir}/lib")
  Dir.mkdir("#{dir}/lib/fx")
  %w[fx_one fx/two fx_never fx_str fx_other fx_named fx_mri fx_dev fx_prod].each do |f|
    File.write("#{dir}/lib/#{f}.rb", "puts 'loaded #{f}'\n")
  end
  $LOAD_PATH.unshift("#{dir}/lib")
  # a gem directory: csv, which spinel has a package for, and two versions
  # of fx_locked, the older one in Gemfile.lock
  { "csv-9.9.9" => "module CSV; FX = :gem; end", "fx_locked-1.0.0" => "puts 'locked 1.0.0'",
    "fx_locked-2.0.0" => "puts 'locked 2.0.0'",
    # (fx_ver-2 is another gem, not a version of fx_ver)
    "fx_ver-1.0.0" => "puts 'ver 1.0.0'", "fx_ver-2-1.0.0" => "puts 'the gem fx_ver-2'" }.each do |gem, src|
    Dir.mkdir("#{dir}/gems") unless File.directory?("#{dir}/gems")
    Dir.mkdir("#{dir}/gems/#{gem}")
    Dir.mkdir("#{dir}/gems/#{gem}/lib")
    File.write("#{dir}/gems/#{gem}/lib/#{gem[/\A[a-z_]+/]}.rb", src + "\n")
  end
  File.write("#{dir}/Gemfile.lock", "GEM\n  remote: https://rubygems.org/\n  specs:\n    csv (9.9.9)\n    fx_locked (1.0.0)\n      fx_one (>= 1)\n\nPLATFORMS\n  ruby\n")
  # the newer version is on $LOAD_PATH already: the locked one still wins
  $LOAD_PATH.unshift("#{dir}/gems/fx_locked-2.0.0/lib", "#{dir}/gems/fx_locked-1.0.0/lib")
  ENV["GEM_HOME"] = dir
  ENV["GEM_PATH"] = dir
  ENV["BUNDLE_GEMFILE"] = "#{dir}/Gemfile"
  p require("bundler/setup")
  p Bundler.root.to_s == dir
  p Bundler::ORIGINAL_ENV.is_a?(Hash)
  Bundler.require(:default, :development)
  require "csv"
  p CSV::FX
  # only the groups asked for; a gem whose own require fails is an error
  Bundler.require(:production)
  File.write("#{dir}/lib/fx_broken.rb", "require 'fx_not_there'\n")
  File.write("#{dir}/Gemfile", "gem 'fx_broken', group: :broken\n")
  Bundler.instance_variable_set(:@definition, nil)
  begin
    Bundler.require(:broken)
  rescue LoadError => e
    puts e.message
  end
  # a Gemfile named by a Gemfile is read from the directory of the first
  File.write("#{dir}/Gemfile", "eval_gemfile 'Gemfile.more'\n")
  File.write("#{dir}/Gemfile.more", "gem 'fx_more'\n")
  File.write("#{dir}/lib/fx_more.rb", "puts 'loaded fx_more'\n")
  Bundler.instance_variable_set(:@definition, nil)
  Dir.chdir("#{dir}/lib") { Bundler.require }
  # the require paths of the gemspec, not always lib
  Dir.mkdir("#{dir}/specifications")
  Dir.mkdir("#{dir}/gems/fx_paths-1.0.0")
  Dir.mkdir("#{dir}/gems/fx_paths-1.0.0/lib")
  Dir.mkdir("#{dir}/gems/fx_paths-1.0.0/lib/deep")
  File.write("#{dir}/specifications/fx_paths-1.0.0.gemspec", "# -*- encoding: utf-8 -*-\n# stub: fx_paths 1.0.0 ruby lib/deep\n")
  p Bundler.installed("fx_paths").map { |v| [v[0], v[1].map { |d| d.delete_prefix(dir) }] }
  # the environment: a block leaves that of the caller as it was
  ENV["FX_KEEP"] = "1"
  Bundler.with_unbundled_env do
    p ENV["BUNDLE_GEMFILE"], ENV["FX_KEEP"]
    ENV["FX_INSIDE"] = "1"
    puts "unbundled"
  end
  p ENV["BUNDLE_GEMFILE"] == "#{dir}/Gemfile", ENV["FX_KEEP"], ENV["FX_INSIDE"]
  p Bundler.original_env == Bundler::ORIGINAL_ENV, Bundler.original_env.equal?(Bundler::ORIGINAL_ENV)
end
