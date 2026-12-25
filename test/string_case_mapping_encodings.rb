# spinel: share
# upcase, downcase, swapcase and capitalize map the letters past ASCII of the
# encodings whose letters CRuby maps, and leave the others' bytes alone.
%w[ISO-8859-1 ISO-8859-2 ISO-8859-3 ISO-8859-4 ISO-8859-5 ISO-8859-6 ISO-8859-7 ISO-8859-8 ISO-8859-9 ISO-8859-10
   ISO-8859-13 ISO-8859-14 ISO-8859-15 ISO-8859-16 Windows-1250 Windows-1251 Windows-1252 Windows-1253 Windows-1254
   Windows-1257 Windows-1255 KOI8-R IBM437 macRoman].each do |en|
  %w[upcase downcase swapcase capitalize].each do |m|
    diff = []
    (0x80..0xFF).each do |c|
      s = c.chr.b.force_encoding(en)
      begin
        r = case m
            when "upcase" then s.upcase
            when "downcase" then s.downcase
            when "swapcase" then s.swapcase
            else s.capitalize
            end
        diff << "%02x:%s" % [c, r.unpack1("H*")] if r.b != s.b
      rescue ArgumentError => e
        diff << "%02x!%s" % [c, e.message]
      end
    end
    puts "#{en} #{m}: #{diff.join(" ")}"
  end
end
["Shift_JIS", "EUC-JP", "GBK", "Big5", "UTF-16LE", "UTF-16BE", "UTF-32LE"].each do |en|
  t = en == "GBK" || en == "Big5" ? "aB\u4e2d\u6587cD" : "aB\u30a2\u30a4\u30a2Zz"
  s = t.encode(en)
  puts "#{en}: #{s.upcase.unpack1("H*")} #{s.downcase.unpack1("H*")} #{s.swapcase.unpack1("H*")} #{s.capitalize.unpack1("H*")} #{s.upcase.encoding}"
end
s = "stra\u00dfe \u00e9\u01c6".encode("UTF-16LE")
puts s.upcase.encode("UTF-8"), s.capitalize.encode("UTF-8"), s.swapcase.encode("UTF-8")
