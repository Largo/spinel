class Drops::Struct
  def self.new(*members)
    klass = Class.new
    klass.const_set(:MEMBERS, members)
    klass
  end
end
