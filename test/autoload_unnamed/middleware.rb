class Drops::Middleware
  def initialize = @stats = Drops::Struct.new(:calling, :writing)
end
