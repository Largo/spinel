# A load or require of a module itself, by extend self or on its singleton
# class, answers a call with no receiver before the one of Kernel.
module Loader
  extend self
  def load(files:, root: nil, **options) = [files, root, options.to_a]
  def load_path(**options) = load(files: 1, **options)
end
p Loader.load_path(root: 2, deep: true)

module Single
  class << self
    def load(files:) = files
    def require(name:) = name
    def run = [load(files: 3), require(name: 4)]
  end
end
p Single.run
class Base; def self.load(x, y:) = [x, y]; end
class Sub < Base; def self.run = load(1, y: 2); end
p Sub.run
