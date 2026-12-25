# -*- encoding: utf-8 -*-

Gem::Specification.new do |s|
  s.name = "hello".freeze
  s.version = "1.0.0".freeze
  s.require_paths = ["lib".freeze]
  s.extensions = ["ext/hello/extconf.rb".freeze]
  s.files = ["ext/hello/extconf.rb".freeze, "ext/hello/hello.c".freeze, "lib/hello.rb".freeze]
  s.summary = "a C extension for the tests of Fluxpinel".freeze
end
