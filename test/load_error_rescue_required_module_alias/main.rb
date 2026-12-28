module Hashes
  begin
    require "set"
    require_relative "native"
    V32 = Native32
  rescue LoadError
    require_relative "pure"
    V32 = Pure32
  end
end
