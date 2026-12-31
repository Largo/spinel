# A match that has to end at the end of the subject or of a line can only end with a few characters. A subject that ends with
# another one is turned away by one look, and every one that does match still does.
WORDS = ["", "a", "s", "S", "x", "matrix", "vertex", "index\n", "indices", "ox", "Quiz", "quiz\n", "quizzes", "datum", "Bus", "status\n",
         "life", "wolf", "\n", "x\n\n", "ox\nindex\ncat", "cat\nox\ndog", "grün", "caf\u00e9", "me\u017f", "\u212a", "\u00df", "a b ", " \t\n", "tab\t"]

PATTERNS = {
  "ix or ex" => /(matr|vert|ind)(?:ix|ex)$/i,
  "one letter" => /s$/i,
  "a class" => /(?:([^f])fe|([lr])f)$/i,
  "\\z" => /(quiz)\z/i,
  "\\Z" => /(quiz)\Z/i,
  "umlaut" => /\u00e9\z|n$/,
  "long s" => /us$/i,
  "k" => /k$/i,
  "blank" => /\A[[:space:]]*\z/,
  "blank line" => /\A\s*$/,
  "word" => /\A[a-z]+\z/,
  "word, first group" => /\A([a-z]*)(x?)\z/,
  "lazy" => /\A[a-z]*?x\z/,
  "empty or x" => /\A(?:x|)\z/,
  "end" => /\z/,
  "line end" => /$/,
  "nothing or s" => /(?:s|)$/,
  "loop to the end" => /(?:o|x)+\z/,
  "possessive" => /[a-z]++\z/,
  "atomic" => /(?>[a-z]*)\Z/,
  "lookahead" => /(?=x\z)./,
  "lookbehind" => /(?<=e)x$/,
  "not followed" => /x(?!\n)$/,
  "newline itself" => /x\n\z/,
  "two ends" => /x$\n\z|dog\z/,
  "back reference" => /(.)\1\z/,
  "any" => /o.\z/,
  "any, all" => /.\z/m,
  "negated" => /[^a-z]\z/,
  "wide class" => /[\u00e0-\u00ff]\z/,
  "condition" => /(o)?(?(1)x|t)$/,
  "keep" => /e\Kx$/,
}

PATTERNS.each do |name, re|
  hits = WORDS.map { |w| (m = re.match(w)) ? m.begin(0) : nil }
  puts "#{name}: #{hits.map { |h| h || "-" }.join(" ")}"
end

# the same through the calls that ask at a position, or for each match
text = "ox index\nthe matrix\nfix"
p text.scan(/\w*x$/), text.scan(/\w+x\z/), text.gsub(/x$/, "<x>"), text.gsub(/$/, "|"), text.sub(/ix\z/, "")
p text.rindex(/x$/), text.rindex(/x$/, 10), text.index(/x$/, 9), text.index(/x\z/, 9), text.rindex(/e\z/)
p text.match?(/e$/), text.match?(/x$/, 17), "abc".match?(/c\z/, 3), "abc".match?(/\z/, 3), "abc".match(/\z/, 3).begin(0)
p text.split(/x$/), text.start_with?(/ox index$/), text.start_with?(/ox$/), text[/\w+$/], text.partition(/ix$/), text.rpartition(/x$/)
p "product".sub(/s$/i, "").sub(/(ss)$/i, '\1').sub(/([ti])um$/i, '\1a')
p "caf\u00e9".match(/(.)\z/)[1], "caf\u00e9".b.match?(/\xA9\z/n), "caf\u00e9".b.match?(/c\z/n), "\xFF".b.match?(/[^a]\z/n)

# a long subject, with the end of a line far away
long = "a" * 5000 + "\nb"
p long.index(/a$/), long.index(/b$/), long.index(/c$/), long.rindex(/a$/), long.rindex(/a\z/), long.scan(/a{3}$/).size, long.index(/a\nb\z/)
p ("ab" * 3000).rindex(/a$/), ("ab" * 3000 + "\n").rindex(/b$/), ("ab" * 3000 + "\n").index(/b\Z/), ("ab" * 3000 + "\n").index(/b\z/)
p (" " * 3000).match?(/\A[[:space:]]*\z/), (" " * 3000 + "x").match?(/\A[[:space:]]*\z/), (" " * 3000 + "x").match?(/\A[[:space:]]*x\z/)
