require_relative "init_values"

def try
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

p InitValues.all
p InitValues::TABLE, InitValues::HALF, InitValues::LIMIT, InitValues::HUGE, InitValues::NAMES
p InitValues::BEGIN, InitValues::END, InitValues.const_get(:END)
p InitValues::NAMES.frozen?, InitValues::NAMES.equal?(InitValues.all[0])
p InitValues.label(:a), InitValues.label("b"), InitValues.label(String), InitValues.label(:none)
p InitValues::Thing.made, InitValues::Thing.built, InitValues::Thing.count, InitValues::Thing.through
try { InitValues::Thing.new }
try { InitValues::Thing.hidden }
p InitValues.verbose, $init_values
p InitValues.pair.sum
p StringIO.new("required").read
p InitValues.asked
