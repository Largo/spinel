require_relative "names"

%w[Foo FOO_1 foo _foo foo1 été @foo @@foo $foo $1 $; $-w foo= Foo= []= [] foo? foo! == + <=> !].each do |name|
  p [name, Names.kinds(name)]
end
p Names.text(:abc), Names.text(:"a b")
p Names.sum(100), Names.sum(0)
[(1..9).step(2), (1..9) % 3, 1.step(by: 3, to: 10), 1.0.step(2.0, 0.5), (0...).step(2), 1..4, 1...4, (..3), [1].each, 7, nil].each do |value|
  p Names.sequence(value)
end
