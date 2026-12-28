module Library
  begin
    require_relative "ext"
    Engine = Ext::Engine
  rescue LoadError
    require_relative "pure"
    Engine = Pure::Engine
  end
end
