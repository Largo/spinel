# A call on a boxed value that may hold the Class object of a class below
# Array gets an arm for that class (`env[k]` is `SeedArmPage[k]` then). The
# arm's value is one more value of the call's boxed answer; judged by its own
# type it contradicted the declared return of a method the program keeps.
class SeedArmPage < Array
  def initialize(records, relation)
    super(records)
    @relation = relation
  end

  def relation
    @relation
  end
end

class SeedArmHeaders
  def initialize(env)
    @env = env
  end

  def [](key)
    @env[SeedArmHeaders.env_name(key)]
  end

  def self.env_name(key)
    key.to_s.upcase
  end
end

def seed_arm_pass(x)
  x
end

things = [{ "A" => "x", "B" => "y" }, SeedArmPage, String, 3]
h = SeedArmHeaders.new(seed_arm_pass({ "A" => "x", "E" => nil }))
puts h["a"]
p h[:e].nil?
h2 = SeedArmHeaders.new(things[ARGV.size])
puts h2[:b]
pg = SeedArmPage.new([1, 2], "r")
p pg.length
puts pg.relation
