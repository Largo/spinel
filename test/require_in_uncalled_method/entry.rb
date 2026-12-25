module Names
  class Entry
    DEFAULT = Kinds::UTF8
    TABLE = Hash.new(DEFAULT).update("C" => Kinds::PRINTABLE)
    def key = TABLE
  end
end
