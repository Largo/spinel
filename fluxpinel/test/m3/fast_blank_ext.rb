# lib/fast_blank.rb, the stand-in for the C extension of the fast_blank gem
require "fast_blank"
["", " ", "\t\n\v\f\r ", "\0", " a ", "\u00A0", "\u3000 \u2003", "\u180E", "\u200B", "é", " \u0085"].each do |s|
  p [s.unpack("U*"), s.blank?, s.blank_as?]
end
p "\xFF".b.blank?
