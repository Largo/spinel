require_relative "encoding_indexes"

p EncodingIndexes.indexes
p EncodingIndexes.names(["é", "é".b, :"é", /é/, Encoding::UTF_8, "é".b.encoding, nil, 1, [], 1.5, Object.new])
