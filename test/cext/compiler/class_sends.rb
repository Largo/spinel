require_relative 'class_sends'

p ClassSends.sends
begin
  ClassSends.lacking
rescue NoMethodError => e
  puts e.message
end
