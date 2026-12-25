# fast_blank.rb -- a stand-in for the C extension of the fast_blank gem (the
# gem has no Ruby file): String#blank? as Ruby's own white space and NUL,
# String#blank_as? as the white space of ActiveSupport. An invalid byte is
# not blank here; the gem raises ArgumentError at it.

class String
  def blank?
    !b.match?(/[^\t-\r \0]/n)
  end

  def blank_as?
    return !match?(/[^\t-\r ]/) if ascii_only?
    return false unless valid_encoding?
    !match?(/[^\t-\r \u0085\u00A0\u1680\u2000-\u200A\u2028\u2029\u202F\u205F\u3000]/)
  end
end
