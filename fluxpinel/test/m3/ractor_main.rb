# Ractor: the main one is the only one
p defined?(Ractor), Ractor.current == Ractor.main, Ractor.main?, Ractor.count
Ractor.current[:a] = 1
p Ractor.current[:a], Ractor[:a], Ractor.current["a"], Ractor.current[:b]
config = { "list" => [+"a", [+"b"]], sym: Struct.new(:x).new(+"s") }
p Ractor.shareable?(config), Ractor.make_shareable(config).equal?(config), Ractor.shareable?(config)
p config.frozen?, config["list"][1][0].frozen?, config[:sym].x.frozen?
p Ractor.shareable?(1), Ractor.shareable?(:a), Ractor.shareable?(String), Ractor.shareable?(+"x"), Ractor.shareable?("x".freeze)
copy = Ractor.make_shareable(source = [+"q"], copy: true)
p copy.equal?(source), source.frozen?, copy.frozen?, copy
