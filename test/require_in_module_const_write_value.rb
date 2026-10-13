# A file required inside a module body whose statements write a constant as
# a value stays in place: the require is hoisted, and its run-time statements
# would otherwise be wrapped in a method, where a constant write is a parse
# error ("dynamic constant assignment"). Sequel's exceptions.rb does
# `(AdvisoryLockError = Class.new(Error)).name`.
module Consts
  require_relative "require_in_module_const_write/lib"
end
p Consts::Y
p Consts::Z
