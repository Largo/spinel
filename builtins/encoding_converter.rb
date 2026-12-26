# The class Converter of Encoding, spliced by the parser when a program names it,
# and loaded by Fluxpinel at the first read of the constant. The conversions are
# the runtime's (lib/sp_econv.c over lib/sp_transcode.c): a converter holds
# the state of its conversion as a String of bytes, and each step answers the
# next state with what it converted. This file is what is around them: the
# options, the path, the errors, the buffers of primitive_convert.
module Spinel__Econv
  native_func :name_of, [:any], :string, "sp_econv_name"
  native_func :str_of, [:any], :string, "sp_enc_str_arg"
  native_func :path, [:string, :string], :any, "sp_econv_path"
  native_func :open, [:string, :string, :int, :int], :any, "sp_econv_open"
  native_func :chain, [:string, :string, :string, :int, :int], :any, "sp_econv_then"
  native_func :step, [:string, :string, :int, :int, :int, :string], :any, "sp_econv_step"
  native_func :errinfo, [:string], :any, "sp_econv_errinfo"
  native_func :raise_error, [:string], :void, "sp_econv_raise"
  native_func :insert, [:string, :string], :any, "sp_econv_insert"
  native_func :putback, [:string, :int], :any, "sp_econv_putback"
  native_func :same, [:string, :string], :bool, "sp_econv_same"

  RESULTS = [:finished, :invalid_byte_sequence, :incomplete_input, :undefined_conversion,
             :destination_buffer_full, :source_buffer_empty, :after_output].freeze
  # What an encoding that does not hold ASCII as ASCII is written from: the
  # last step of a conversion to one, which the decorators come before.
  ASCII_COMPAT = {
    "UTF-16BE" => "UTF-8", "UTF-16LE" => "UTF-8", "UTF-32BE" => "UTF-8", "UTF-32LE" => "UTF-8",
    "UTF-16" => "UTF-8", "UTF-32" => "UTF-8", "CESU-8" => "UTF-8", "IBM037" => "ISO-8859-1",
    "ISO-2022-JP" => "stateless-ISO-2022-JP", "CP50220" => "CP51932", "CP50221" => "CP51932",
    "ISO-2022-JP-KDDI" => "stateless-ISO-2022-JP-KDDI"
  }.freeze
  # the decorators in the order a path has them: the flag, the name in a path
  # and the name in a description
  DECORATORS = [
    [0x8000, "xml_text_escape", "xml_text"], [0x10000, "xml_attr_content_escape", "xml_attr_content"],
    [0x100000, "xml_attr_quote", "xml_attr_quote"], [0x1000, "crlf_newline", "crlf_newline"],
    [0x2000, "cr_newline", "cr_newline"], [0x4000, "lf_newline", "lf_newline"],
    [0x100, "universal_newline", "universal_newline"]
  ].freeze
  NEWLINES = 0x7100

  def self.int_of(v)
    return v if v.is_a?(Integer)
    raise TypeError, "no implicit conversion from nil to integer" if v.nil?
    unless v.respond_to?(:to_int)
      name = v == true ? "true" : v == false ? "false" : v.class.to_s
      raise TypeError, "no implicit conversion of #{name} into Integer"
    end
    v.to_int
  end

  # the options of a conversion as its flags
  def self.flags_of(opts)
    flags = 0
    invalid = opts[:invalid]
    unless invalid.nil?
      raise ArgumentError, "unknown value for invalid character option" unless invalid == :replace
      flags |= 0x02
    end
    undef_ = opts[:undef]
    unless undef_.nil?
      raise ArgumentError, "unknown value for undefined character option" unless undef_ == :replace
      flags |= 0x20
    end
    flags |= 0x20 if !opts[:replace].nil? && flags & 0x02 == 0
    xml = opts[:xml]
    unless xml.nil?
      raise ArgumentError, "unexpected value for xml option" unless xml.is_a?(Symbol)
      flags |= case xml
               when :text then 0x8030
               when :attr then 0x110030
               else raise ArgumentError, "unexpected value for xml option: #{xml}"
               end
    end
    newline = opts[:newline]
    unless newline.nil?
      raise ArgumentError, "unexpected value for newline option" unless newline.is_a?(Symbol)
      return flags | case newline
                     when :universal then 0x100
                     when :crlf then 0x1000
                     when :cr then 0x2000
                     when :lf then 0x4000
                     else raise ArgumentError, "unexpected value for newline option: #{newline}"
                     end
    end
    flags |= 0x100 if opts[:universal_newline]
    flags |= 0x1000 if opts[:crlf_newline]
    flags |= 0x2000 if opts[:cr_newline]
    flags |= 0x4000 if opts[:lf_newline]
    flags
  end

  # the flags of a call: its third argument, or its options
  def self.flags_given(flags, opts)
    return flags_of(opts) if flags.nil?
    raise ArgumentError, "wrong number of arguments (given 4, expected 2..3)" unless opts.empty?
    int_of(flags)
  end

  def self.decorators(flags) = DECORATORS.select { |d| flags & d[0] != 0 }

  def self.describe(src, dst, flags)
    names = [src, dst].reject(&:empty?).join(" to ")
    marks = [DECORATORS[6], *DECORATORS[3, 3], *DECORATORS[0, 3]].select { |d| flags & d[0] != 0 }.map { |d| d[2] }.join(",")
    return names.empty? ? "no-conversion" : names if marks.empty?
    names.empty? ? marks : "#{names} with #{marks}"
  end

  def self.not_found(src, dst, flags)
    raise Encoding::ConverterNotFoundError, "code converter not found (#{describe(src, dst, flags)})"
  end

  # the newline decorator of `flags` as the runtime numbers them, nil for two
  # that exclude each other
  def self.newline_of(flags)
    case flags & NEWLINES
    when 0 then 0
    when 0x100 then 1
    when 0x1000 then 2
    when 0x2000 then 3
    when 0x4000 then 4
    end
  end

  def self.xml_of(flags)
    return nil if flags & 0x18000 == 0x18000
    (flags & 0x8000 == 0 ? 0 : 1) | (flags & 0x10000 == 0 ? 0 : 2) | (flags & 0x100000 == 0 ? 0 : 4)
  end

  # the steps of a conversion with its decorators, as convpath lists them
  def self.steps(names, flags)
    pairs = names.each_cons(2).map { |a, b| [Encoding.find(a), Encoding.find(b)] }
    marks = decorators(flags).map { |d| d[1] }
    return pairs + marks unless names.size > 1 && ASCII_COMPAT.key?(names.last)
    pairs[0...-1] + marks + pairs[-1..]
  end
end

class Encoding::Converter
  INVALID_MASK = 0x0f
  INVALID_REPLACE = 0x02
  UNDEF_MASK = 0xf0
  UNDEF_REPLACE = 0x20
  UNDEF_HEX_CHARREF = 0x30
  PARTIAL_INPUT = 0x20000
  AFTER_OUTPUT = 0x40000
  UNIVERSAL_NEWLINE_DECORATOR = 0x100
  LF_NEWLINE_DECORATOR = 0x4000
  CRLF_NEWLINE_DECORATOR = 0x1000
  CR_NEWLINE_DECORATOR = 0x2000
  XML_TEXT_DECORATOR = 0x8000
  XML_ATTR_CONTENT_DECORATOR = 0x10000
  XML_ATTR_QUOTE_DECORATOR = 0x100000

  # (new(convpath) and new(source, destination[, flags or options]). What a
  # conversion changes stands in an Array of its own, so a frozen converter
  # converts, as CRuby's does: its state and its last result.)
  def initialize(source = :__sp_none, destination = :__sp_none, flags = nil, **opts)
    @__sp_repl = nil
    if destination == :__sp_none
      unless source.is_a?(Array) && opts.empty?
        raise ArgumentError, "wrong number of arguments (given #{source == :__sp_none ? 0 : 1}, expected 2..3)"
      end
      __sp_open_path(source)
      return
    end
    @__sp_flags = Spinel__Econv.flags_given(flags, opts)
    @__sp_src = Spinel__Econv.name_of(source)
    @__sp_dst = Spinel__Econv.name_of(destination)
    @__sp_steps = nil
    repl = flags.nil? && !opts[:replace].nil? ? Spinel__Econv.str_of(opts[:replace]) : nil
    if repl && !repl.valid_encoding?
      raise ArgumentError, "replacement string is broken: #{repl.dump} as #{repl.encoding}"
    end
    __sp_open(@__sp_flags)
    begin
      @__sp_repl = __sp_own(repl) if repl
    rescue EncodingError
      Spinel__Econv.not_found(@__sp_src, @__sp_dst, @__sp_flags)
    end
  end

  # (CRuby's copy is a converter nothing opened)
  def initialize_copy(other)
    @__sp_at = nil
  end

  def self.asciicompat_encoding(encoding)
    name = Spinel__Econv::ASCII_COMPAT[Spinel__Econv.name_of(encoding)]
    name && Encoding.find(name)
  end

  def self.search_convpath(source, destination, flags = nil, **opts)
    flags = Spinel__Econv.flags_given(flags, opts)
    src = Spinel__Econv.name_of(source)
    dst = Spinel__Econv.name_of(destination)
    names = Spinel__Econv.path(src, dst)
    Spinel__Econv.not_found(src, dst, flags) if names.nil? || Spinel__Econv.newline_of(flags).nil? || Spinel__Econv.xml_of(flags).nil?
    Spinel__Econv.steps(names, flags)
  end

  def source_encoding
    __sp_opened
    @__sp_src.empty? ? nil : Encoding.find(@__sp_src)
  end

  def destination_encoding
    __sp_opened
    @__sp_dst.empty? ? nil : Encoding.find(@__sp_dst)
  end

  def convpath
    __sp_opened
    return @__sp_steps.map { |s| s.is_a?(Array) ? s.dup : s.dup } if @__sp_steps
    names = @__sp_src.empty? ? [] : Spinel__Econv.path(@__sp_src, @__sp_dst)
    Spinel__Econv.steps(names, @__sp_flags)
  end

  def replacement
    __sp_opened
    return @__sp_repl.dup if @__sp_repl
    return "?".b if @__sp_dst.empty?
    __sp_insert_name == "UTF-8" ? +"\uFFFD" : "?".encode("US-ASCII")
  end

  def replacement=(string)
    s = Spinel__Econv.str_of(string)
    __sp_opened
    begin
      @__sp_repl = __sp_own(s)
      raise EncodingError if Spinel__Econv.insert(__sp_opened[0], @__sp_repl).nil?
    rescue EncodingError
      raise Encoding::UndefinedConversionError, "replacement character setup failed"
    end
    string
  end

  def convert(source_string)
    r = __sp_step(Spinel__Econv.str_of(source_string), -1, 1)
    Spinel__Econv.raise_error(@__sp_at[0]) if __sp_error?
    raise ArgumentError, "converter already finished" if r[0] == 0
    __sp_tag(r[2])
  end

  def finish
    r = __sp_step("", -1, 0)
    Spinel__Econv.raise_error(@__sp_at[0]) if __sp_error?
    __sp_tag(r[2])
  end

  def primitive_convert(source_buffer, destination_buffer, destination_byteoffset = nil, destination_bytesize = nil,
                        flags = nil, partial_input: nil, after_output: nil, **opts)
    if flags.nil?
      f = (partial_input ? 1 : 0) | (after_output ? 2 : 0)
    else
      unless partial_input.nil? && after_output.nil? && opts.empty?
        raise ArgumentError, "wrong number of arguments (given 6, expected 2..5)"
      end
      given = Spinel__Econv.int_of(flags)
      f = (given & PARTIAL_INPUT == 0 ? 0 : 1) | (given & AFTER_OUTPUT == 0 ? 0 : 2)
    end
    size = destination_bytesize.nil? ? -1 : Spinel__Econv.int_of(destination_bytesize)
    raise TypeError, "no implicit conversion of nil into String" if destination_buffer.nil?
    raise ArgumentError, "cannot convert into the source string" if source_buffer.equal?(destination_buffer) && !source_buffer.frozen?
    raise ArgumentError, "negative output_bytesize" if size < 0 && !destination_bytesize.nil?
    encoding = destination_buffer.encoding
    held = destination_buffer.bytesize
    offset = destination_byteoffset.nil? ? held : Spinel__Econv.int_of(destination_byteoffset)
    raise ArgumentError, "negative output_byteoffset" if offset < 0
    raise ArgumentError, "output_byteoffset too big" if offset > held
    destination_buffer.force_encoding(Encoding::BINARY)
    if source_buffer.nil?
      r = __sp_step("", size, f)
    else
      r = __sp_step(source_buffer, size, f)
      read = r[3]
      source_buffer.replace(source_buffer.byteslice(read, source_buffer.bytesize - read)) if read > 0
    end
    destination_buffer.replace(destination_buffer.byteslice(0, offset)) if offset < held
    destination_buffer << r[2]
    destination_buffer.force_encoding(@__sp_dst.empty? ? encoding : Encoding.find(@__sp_dst))
    Spinel__Econv::RESULTS[r[0]]
  end

  def primitive_errinfo
    result = Spinel__Econv::RESULTS[__sp_opened[1]]
    return [result, nil, nil, nil, nil] unless __sp_error?
    [result, *Spinel__Econv.errinfo(@__sp_at[0])]
  end

  def last_error
    return nil unless __sp_error?
    begin
      Spinel__Econv.raise_error(@__sp_at[0])
    rescue EncodingError => e
      e
    end
  end

  def insert_output(string)
    __sp_opened
    s = __sp_own(Spinel__Econv.str_of(string))   # (a to_str of the program can move the converter on)
    state = Spinel__Econv.insert(__sp_opened[0], s)
    s.encode(@__sp_dst) if state.nil?   # (raises what the character is missing from)
    @__sp_at[0] = state
    nil
  end

  def putback(max_numbytes = nil)
    n = max_numbytes.nil? ? -1 : Spinel__Econv.int_of(max_numbytes)
    raise ArgumentError, "negative string size (or size too big)" if n < 0 && !max_numbytes.nil?
    r = Spinel__Econv.putback(__sp_opened[0], n)
    @__sp_at[0] = r[0]
    @__sp_src.empty? ? r[1] : r[1].force_encoding(Encoding.find(@__sp_src))
  end

  def ==(other)
    return nil unless other.is_a?(Encoding::Converter)
    other.__send__(:__sp_same?, @__sp_src, @__sp_dst, @__sp_flags, @__sp_repl, __sp_opened[0])
  end

  def inspect
    return "#<#{self.class}: uninitialized>" if @__sp_at.nil?
    "#<#{self.class}: #{Spinel__Econv.describe(@__sp_src, @__sp_dst, @__sp_flags)}>"
  end

  private

  def marshal_dump = raise(TypeError, "no _dump_data is defined for class Encoding::Converter")

  def __sp_same?(src, dst, flags, repl, state)
    src == @__sp_src && dst == @__sp_dst && flags == @__sp_flags && repl == @__sp_repl &&
      Spinel__Econv.same(state, __sp_opened[0])
  end

  def __sp_open(marks)
    newline = Spinel__Econv.newline_of(marks)
    xml = Spinel__Econv.xml_of(marks)
    state = newline.nil? || xml.nil? ? nil : Spinel__Econv.open(@__sp_src, @__sp_dst, newline, xml)
    Spinel__Econv.not_found(@__sp_src, @__sp_dst, @__sp_flags) if state.nil?
    @__sp_at = [state, 5]
  end

  def __sp_opened
    raise TypeError, "uninitialized encoding converter" if @__sp_at.nil?
    @__sp_at
  end

  def __sp_error? = __sp_opened[1].between?(1, 3)

  # new(convpath): each step converts what the one before it made, and a
  # decorator is one over its bytes
  def __sp_open_path(path)
    pairs = []
    steps = []
    state = nil
    path.each do |step|
      if step.is_a?(Array)
        raise ArgumentError, "not a 2-element array in convpath" unless step.size == 2
        a = Spinel__Econv.name_of(step[0])
        b = Spinel__Econv.name_of(step[1])
        hops = Spinel__Econv.path(a, b)
        raise ArgumentError, "adding conversion failed: #{a} to #{b}" if hops.nil?
        pairs << [a, b]
        steps.concat(Spinel__Econv.steps(hops, 0))
        marks = 0
      else
        a = b = ""
        name = Spinel__Econv.str_of(step)
        mark = Spinel__Econv::DECORATORS.find { |d| d[1] == name }
        raise ArgumentError, "decoration failed: #{name}" if mark.nil?
        steps << name
        marks = mark[0]
      end
      newline = Spinel__Econv.newline_of(marks)
      xml = Spinel__Econv.xml_of(marks)
      state = state.nil? ? Spinel__Econv.open(a, b, newline, xml) : Spinel__Econv.chain(state, a, b, newline, xml)
    end
    @__sp_flags = 0
    @__sp_src = pairs.empty? ? "" : pairs.first[0]
    @__sp_dst = pairs.empty? ? "" : pairs.last[1]
    @__sp_steps = steps
    @__sp_at = [state || Spinel__Econv.open("", "", 0, 0), 5]
  end

  # one step of the conversion, whose state and result are kept
  def __sp_step(source, size, how)
    at = __sp_opened
    on_error = @__sp_flags & INVALID_MASK == INVALID_REPLACE ? 1 : 0
    case @__sp_flags & UNDEF_MASK
    when UNDEF_REPLACE then on_error |= 2
    when UNDEF_HEX_CHARREF then on_error |= 4
    end
    r = Spinel__Econv.step(at[0], source, size, how, on_error, on_error & 3 == 0 ? "" : replacement)
    at[0] = r[1]
    at[1] = r[0]
    r
  end

  # the encoding insert_output and the replacement are held in: the
  # destination, or what an encoding without ASCII is written from
  def __sp_insert_name = Spinel__Econv::ASCII_COMPAT[@__sp_dst] || @__sp_dst
  def __sp_own(string)
    return string.dup if @__sp_dst.empty?
    name = __sp_insert_name
    if name.start_with?("stateless") && @__sp_steps && @__sp_steps.last.is_a?(String) && !string.ascii_only?
      raise NotImplementedError, "characters other than ASCII's put behind the #{@__sp_steps.last} of a converter to #{@__sp_dst}"
    end
    # (the stateless forms of ISO-2022-JP have no converter of their own here)
    string.encode(name.start_with?("stateless") ? "UTF-8" : name)
  end

  def __sp_tag(bytes) = @__sp_dst.empty? ? bytes : bytes.force_encoding(Encoding.find(@__sp_dst))
end
