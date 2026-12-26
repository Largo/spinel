module InitReads
  VERSION = "1.2.3 \u00e9".freeze
  NAME = "init"
  MARKER = BasicObject.new
end
require_relative "init_reads"

p InitReads.digest, InitReads.short
p InitReads.kept?(InitReads::MARKER), InitReads.kept?(Object.new)
