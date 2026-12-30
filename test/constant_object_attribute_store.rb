# A store through the attribute of an object that a constant holds is a use of
# the attribute's Array or Hash as one through any other name of the object is.
class Config; attr_accessor :items, :opts, :rows; end
CFG = Config.new
CFG.items = [3, 1, 2]
CFG.items << "x"
p CFG.items
CFG.rows = [3, 1, 2]
CFG.rows[1] = :k
p CFG.rows
opts = { a: 1 }
CFG.opts = opts
CFG.opts["b"] = 2
p opts, CFG.opts

class Reg; attr_accessor :list, :map; end
REG = Reg.new
list = [1.5, 2.5]
REG.list = list
REG.list << 9
p list, REG.list, list.equal?(REG.list)
map = { a: 1 }
REG.instance_variable_set(:@map, map)
REG.instance_variable_get(:@map)["b"] = 2
p map, REG.map
