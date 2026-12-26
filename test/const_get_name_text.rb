# const_get, const_defined? and const_set of literal names that no constant can have
module Deep; module In; end; end
def try
  yield
rescue NameError => e
  p e.class, e.message
end
try { Object.const_get("<a b='%20'>\n") }
try { Object.const_get("A \"quoted\" %s name\n") }
try { Deep.const_get("a\"b") }
try { Deep::In.const_get("A\tb") }
try { Deep.const_get("Missing") }
try { Object.const_get(:Missing) }
try { Object.const_defined?("A\nb") }
try { Deep.const_set("a \"b\"\n", 1) }
%i[const_get const_defined?].each { |m| try { Deep.public_send(m, "<\"%d\n>") } }

# names the program computes
["A b", "a", "", "B\u00e4r", "A-b", "A?", "Deep:In", "9a", "@a", "None", "\u00c4b\n"].each do |name|
  try { Object.const_get(name) }
  try { Deep.const_get(name) }
  try { p Object.const_defined?(name) }
  try { p Deep.const_defined?(name.to_sym) }
end
%w[Deep::In Deep].each { |name| p Object.const_get(name), Object.const_defined?(name) }
