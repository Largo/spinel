# sub with a block whose value cannot be joined to what follows the match
# names the subject's encoding first, as CRuby checks the value against the
# whole subject; gsub names what it has joined so far.
def t(label)
  r = yield
  puts "#{label}: #{r.inspect} #{r.encoding}"
rescue Encoding::CompatibilityError => e
  puts "#{label}: #{e.message}"
end

b = "abc\xFF".b
t("binary sub") { b.sub("b") { "é" } }
t("binary gsub") { b.gsub("b") { "é" } }
t("binary sub re") { b.sub(/b/) { "é" } }
t("binary sub!") { c = b.dup; c.sub!("b") { "é" }; c }
t("binary head sub") { "\xFFab".b.sub("b") { "é" } }
t("binary matched") { "a\xFFb".b.sub("\xFF".b) { "é" } }
u = "abcé"
t("text sub") { u.sub("b") { "\xFF".b } }
t("text gsub") { u.gsub("b") { "\xFF".b } }
t("text sub re") { u.sub(/b/) { "\xFF".b } }
t("text ascii bytes") { u.sub("b") { "x".b } }
t("text head sub") { "éab".sub("b") { "\xFF".b } }
t("ascii text") { "abc".sub("b") { "\xFF".b } }
