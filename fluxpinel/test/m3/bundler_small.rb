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
    group :development, :test do
      gem "fx_dev"
    end
    group :production do
      gem "fx_prod"
    end
  G
  Dir.mkdir("#{dir}/lib")
  Dir.mkdir("#{dir}/lib/fx")
  %w[fx_one fx/two fx_never fx_other fx_named fx_mri fx_dev fx_prod].each do |f|
    File.write("#{dir}/lib/#{f}.rb", "puts 'loaded #{f}'\n")
  end
  $LOAD_PATH.unshift("#{dir}/lib")
  ENV["BUNDLE_GEMFILE"] = "#{dir}/Gemfile"
  p require("bundler/setup")
  p Bundler.root.to_s == dir
  p Bundler::ORIGINAL_ENV.is_a?(Hash)
  Bundler.require(:default, :development)
  Bundler.with_unbundled_env { puts "unbundled" }
end
