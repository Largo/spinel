# frozen_string_literal: true

# rb_sys/mkmf of Fluxpinel
#
# A gem with a Rust part calls create_rust_makefile from its extconf.rb. Its
# Rust code talks to CRuby through the crates magnus and rb-sys, which read
# CRuby's own headers and object layout, so it cannot be built for Fluxpinel
# as it is. For the gems named under cext/rust/ there is a stand-in here
# instead: a small crate that puts the same Rust library behind a plain C
# interface, and a glue.c that defines the gem's methods with it. The gem's
# Ruby files load that library like the real one.
#
# create_rust_makefile builds the stand-in's crate with cargo (pinned by the
# gem's own Cargo.lock where it has one) and hands glue.c and the static
# library to create_makefile.

require "mkmf"
require "fileutils"
require "shellwords"

module RbSys
  # What the block of create_rust_makefile gets: every setting is taken and
  # left unused.
  class Builder
    def method_missing(name, *args)
      name.to_s.end_with?("=") ? args.first : nil
    end

    def respond_to_missing?(*) = true
  end
end

def create_rust_makefile(target, &block)
  name = File.basename(target)
  standin = File.join(__dir__, "..", "rust", name)
  unless File.file?(File.join(standin, "Cargo.toml"))
    abort "rb_sys/mkmf: #{name} is a Rust extension built on CRuby's internals, " \
          "and Fluxpinel has no stand-in for it (see docs/cext.md)"
  end
  block&.call(RbSys::Builder.new)
  cargo = ENV["CARGO"] || find_executable("cargo") or abort "rb_sys/mkmf: #{name} needs cargo (Rust) to build"

  crate = File.expand_path("rust-#{name}")
  FileUtils.rm_rf(crate)
  FileUtils.mkdir_p(crate)
  FileUtils.cp_r(Dir.glob(File.join(standin, "*")), crate)
  # the versions the gem itself was released with
  dir = $srcdir
  3.times do
    lock = File.join(dir, "Cargo.lock")
    if File.file?(lock)
      FileUtils.cp(lock, File.join(crate, "Cargo.lock"))
      break
    end
    dir = File.dirname(dir)
  end

  target_dir = File.expand_path("rust-target")
  puts "building the Rust library of #{name} (this takes a while)"
  cmd = "#{cargo.shellescape} build --release --manifest-path #{File.join(crate, 'Cargo.toml').shellescape} " \
        "--target-dir #{target_dir.shellescape}"
  system(cmd) or abort "rb_sys/mkmf: cargo build of #{name} failed"
  lib = Dir.glob(File.join(target_dir, "release", "*.a")).first or abort "rb_sys/mkmf: cargo left no static library"

  $VPATH << crate
  $srcs = ["glue.c"]
  $LOCAL_LIBS << " " << lib.shellescape << " -lpthread -ldl"
  create_makefile(target)
end
