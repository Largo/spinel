# spinel: not-cruby -- CRuby has a to_proc for every Symbol
# A send of the name to_proc where only the run makes the name raises
# NotImplementedError for a boxed Symbol, and NoMethodError for a receiver
# that has no to_proc.
def try
  p yield
rescue StandardError, NotImplementedError => e
  puts "#{e.class}: #{e.message}"
end

row = [1, "x", :upcase]
name = "TO_PROC".downcase
try { row[2].send(name).call("q") }
try { row[2].public_send(name) }
try { row[0].send(name) }
try { row[1].public_send(name) }
try { row[2].send("TO_S".downcase) }
try { row[2].respond_to?(name) }
