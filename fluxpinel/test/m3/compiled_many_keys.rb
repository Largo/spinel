# many String keys in a method that is compiled as a part of its caller
eval "def many(r)\n#{(0...40).map { |i| "r << { 'k#{i}' => #{i} }" }.join("\n")}\nr.size\nend"
def calls_many(x) = x ? many([]) : 0
60.times { calls_many(nil) }
p calls_many(1)
10.times do |n|
  eval "def many#{n}(r)\n#{(0...30).map { |i| "r << { 'k#{n}x#{i}' => 'v#{i}' }" }.join("\n")}\nr.size\nend\ndef calls#{n}(x) = x ? many#{n}([]) : 0"
  40.times { send(:"calls#{n}", nil) }
  p send(:"calls#{n}", 1)
end
