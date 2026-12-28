# A constant written in the block that makes a class belongs to the scope
# around the block, also where a class and a name of the run look it up
module App
  Dyn = Class.new do
    LEX = 3
    def go = LEX
  end
  Pt = Struct.new(:x) do
    ORIGIN = "o"
    def o = ORIGIN
  end
  Point = Data.define(:x) do
    UNIT = 1.5
  end
  Mod = Module.new { INMOD = [1] }
  [1].each { INBLK = 4 }
  Own = Struct.new(:y) do
    self::KEPT = :own
  end
end
Top = Struct.new(:a) do
  TOPLEX = :t
end
class Host
  In = Class.new(StandardError) { CODE = 5 }
  class Kid < Host
  end
end

def look(m, n)
  m.const_get(n).inspect
rescue NameError => e
  "#{e.class}: #{e.message}"
end
names = %w[LEX ORIGIN UNIT INMOD INBLK TOPLEX CODE KEPT]
[App, App::Dyn, App::Pt, App::Point, App::Mod, App::Own, Top, Host, Host::In, Host::Kid, Object].each do |m|
  names.each { |n| puts "#{m} #{n} #{look(m, n)} #{m.const_defined?(n)}" }
end
p App::LEX, App::ORIGIN, App.const_get(:LEX), App::UNIT, TOPLEX, Host::CODE, App::Pt.new(1).o, App::Dyn.new.go
