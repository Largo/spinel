# ox.rb -- a stand-in for the C extension of the ox gem, in Ruby, for its
# generic and its Hash side: Ox.dump and Ox.to_xml of a Document or an
# Element, Ox.parse, and Ox.load with mode :generic, :hash or :hash_no_attrs.
# The object mode (Ox.dump of any other object, Ox.parse_obj), the SAX parsers
# and Ox::Builder raise NotImplementedError. A ParseError does not name the
# line of the C file.

require "strscan"

module Ox
  @default_options = {
    encoding: nil, margin: "", indent: 2, trace: 0, with_dtd: false, with_xml: false, with_instruct: false,
    circular: false, xsd_date: false, mode: nil, effort: :strict, symbolize_keys: true, skip: :skip_white, smart: false,
    convert_special: true, invalid_replace: false, no_empty: false, with_cdata: false, strip_namespace: false,
    overlay: nil, element_key_mod: nil, attr_key_mod: nil
  }

  class Writer # :nodoc:
    ESCAPES = { "&" => "&amp;", "<" => "&lt;", ">" => "&gt;", '"' => "&quot;" }.freeze
    INVALID = /[\x00-\x08\x0B\x0C\x0E-\x1F]/n
    MAX_DEPTH = 1000

    def initialize(options)
      @options = options
      @indent = options[:indent]
      @out = "".b
      @encoding = options[:encoding]
      # an :invalid_replace of nil asks for a reference, false for an error
      @invalid = options[:invalid_replace]
    end

    def dump(node)
      case node
      when Document then document(node)
      when Element then element(node, 0)
      else
        raise NotImplementedError, "Ox.dump of #{node.class}: only an Ox::Document and an Ox::Element here"
      end
      @out << "\n" if @indent >= 0
      @encoding ? @out.force_encoding(@encoding) : @out
    end

    private

    def document(node)
      attributes = node.attributes
      @encoding ||= attributes[:encoding]
      if @options[:with_xml]
        @out << @options[:margin].b << "<?xml"
        each_attribute(attributes)
        @out << "?>"
      end
      if @options[:with_instruct]
        @out << "\n" unless @out.empty?
        @out << @options[:margin].b << '<?ox version="1.0" mode="generic"?>'
      end
      nodes(node.nodes, -1)
    end

    def line(depth)
      @out << "\n" << @options[:margin].b << " " * (depth * @indent) if @indent >= 0
    end

    def element(node, depth)
      name = name!(node.value)
      line(depth)
      @out << "<" << name
      each_attribute(node.attributes)
      if !node.nodes.empty?
        @out << ">"
        line(depth) if nodes(node.nodes, depth)
        @out << "</" << name << ">"
      elsif @options[:no_empty]
        @out << "></" << name << ">"
      else
        @out << "/>"
      end
    end

    # Whether the end of the element goes on a line of its own
    def nodes(nodes, depth)
      raise SystemStackError, "maximum depth exceeded" if depth > MAX_DEPTH
      ends = true
      nodes.each_with_index do |node, i|
        case node
        when Element then element(node, depth + 1)
        when Instruct
          instruct(node)
          ends = i < nodes.size - 1
        when String
          text(node, /[&<>]/n)
          ends = i < nodes.size - 1
        when Comment then markup(node, depth + 1, "<!--", "-->")
        when Raw then markup(node, depth + 1, "", "")
        when CData then markup(node, depth + 1, "<![CDATA[", "]]>")
        when DocType then markup(node, depth + 1, "<!DOCTYPE ", ">")
        else raise TypeError, "Unexpected class, #{node.class}, while dumping generic XML\n"
        end
      end
      ends
    end

    def markup(node, depth, head, tail)
      return unless node.value.is_a?(String)
      value = node.value.b
      unless node.is_a?(Raw)
        valid!(value)
        value = value.gsub("]]>", "]]]]><![CDATA[>") if node.is_a?(CData)
      end
      line(depth)
      @out << head << value << tail
    end

    def instruct(node)
      @out << "<?" << valid!(node.value.b)
      if node.content.is_a?(String)
        content = valid!(node.content.b)
        @out << " " unless content.start_with?(" ")
        @out << content
      else
        each_attribute(node.attributes)
      end
      @out << "?>"
    end

    def each_attribute(attributes)
      attributes&.each_pair do |name, value|
        @out << " " << name!(name.to_s) << '="'
        text(value.to_s, /[&<>"]/n)
        @out << '"'
      end
    end

    def name!(name)
      name = name.b
      raise SyntaxError, "'#{name}' is not a valid XML name." if name.match?(%r{[\x00-\x20<>&"'/=]}n)
      name
    end

    def valid!(value)
      if (bad = value[INVALID])
        raise SyntaxError, format("'\\#x%02x' is not a valid XML character.", bad.ord)
      end
      value
    end

    def text(value, special)
      value = value.b
      if value.match?(INVALID)
        valid!(value) if @invalid == false
        parts = value.split(/([\x00-\x08\x0B\x0C\x0E-\x1F])/n)
        parts.each do |part|
          if !part.match?(INVALID) then @out << part.gsub(special, ESCAPES)
          elsif @invalid then @out << @invalid.b
          elsif part != "\0" then @out << format("&#x%04x;", part.ord)
          end
        end
      else
        @out << (value.match?(special) ? value.gsub(special, ESCAPES) : value)
      end
    end
  end
  private_constant :Writer

  # Reads a document and gives its parts to a builder of nodes or of a Hash
  class Reader # :nodoc:
    SPECIAL = { "amp" => "&", "lt" => "<", "gt" => ">", "quot" => '"', "apos" => "'", "nbsp" => "\u00A0" }.freeze
    NAME = %r{[^\s/>=<?]+}

    def initialize(xml, options, builder)
      @encoding = options[:encoding] ? Encoding.find(options[:encoding]) : xml.encoding
      @scan = StringScanner.new(xml.b.delete_prefix("\xEF\xBB\xBF".b))
      @options = options
      @builder = builder
      @open = []
    end

    def read
      s = @scan
      s.skip(/\s+/)
      until s.eos?
        if @open.empty?
          s.skip(/\s+/)
          break if s.eos?
          fail!("expected <") unless s.check(/</)
        elsif (text = s.scan(/[^<]+/))
          @builder.text(convert(space(text))) if text.match?(/\S/)
          next
        end
        markup(s)
      end
      fail!("document not terminated") unless @open.empty?
      @builder.result
    end

    private

    def fail!(what)
      before = @scan.string.byteslice(0, @scan.pos)
      line = before.count("\n") + 1
      column = before.bytesize - (before.rindex("\n") || -1)
      raise ParseError, "invalid format, #{what} at line #{line}, column #{column}"
    end

    def markup(s)
      if s.skip(/<!--/)
        text = s.scan_until(/-->/) or fail!("comment not terminated")
        @builder.comment(utf8(text.delete_suffix("-->").lstrip))
      elsif s.skip(/<!\[CDATA\[/)
        text = s.scan_until(/\]\]>/) or fail!("CDATA not terminated")
        @builder.cdata(utf8(text.delete_suffix("]]>")))
      elsif s.skip(/<!DOCTYPE\s+/i)
        depth = 0
        from = s.pos
        while (char = s.getch)
          depth += 1 if char == "["
          depth -= 1 if char == "]"
          break if char == ">" && depth <= 0
        end
        fail!("prolog not terminated") if char.nil?
        @builder.doctype(utf8(s.string.byteslice(from, s.pos - from - 1)))
      elsif s.skip(/<\?/)
        target = s.scan(NAME) or fail!("processing instruction missing a target")
        from = s.pos
        s.scan_until(/\?>/) or fail!("processing instruction not terminated")
        body = s.string.byteslice(from, s.pos - from - 2)
        attributes = body.scan(/([^\s=]+)\s*=\s*(?:"([^"]*)"|'([^']*)')/n).to_h { |name, a, b| [name, a || b] }
        if target == "xml" && attributes["encoding"]
          begin
            @encoding = Encoding.find(attributes["encoding"])
          rescue ArgumentError
            nil
          end
        end
        @builder.instruct(utf8(target), attributes.transform_values { |value| convert(value) }, utf8(body))
      elsif s.skip(%r{</})
        name = s.scan(NAME)
        fail!("elements overlap") unless name && @open.pop == name
        s.skip(/\s*>/) or fail!("expected >")
        @builder.close
      else
        s.skip(/</)
        start(s)
      end
    end

    def start(s)
      name = s.scan(NAME) or fail!("element name missing")
      attributes = {}
      loop do
        s.skip(/\s+/)
        if s.skip(%r{/>})
          @builder.open(utf8(name), attributes)
          return @builder.close
        elsif s.skip(/>/)
          @open.push(name)
          return @builder.open(utf8(name), attributes)
        end
        key = s.scan(NAME) or fail!("document not terminated")
        s.skip(/\s*=\s*/) or fail!("no attribute value")
        value = s.scan(/"[^"]*"|'[^']*'/) or fail!("expected a quote character")
        attributes[utf8(key)] = convert(value[1..-2])
      end
    end

    def utf8(bytes) = bytes.dup.force_encoding(@encoding)

    # White space of a text: every run is one space, unless :skip says else
    def space(text)
      case @options[:skip]
      when :skip_none then text
      when :skip_return then text.delete("\r")
      when :skip_off then text
      else text.gsub(/\s+/, " ")
      end
    end

    def convert(bytes)
      text = utf8(bytes)
      return text unless @options[:convert_special] && bytes.include?("&")
      text.gsub(/&(?:#x(\h+)|#(\d+)|(\w+));/) do |reference|
        if $1 then [$1.hex].pack("U")
        elsif $2 then [$2.to_i].pack("U")
        else SPECIAL.fetch($3) { reference }
        end
      end
    end
  end
  private_constant :Reader

  class NodeBuilder # :nodoc:
    def initialize(options)
      @symbols = options[:symbolize_keys]
      @cdata = true
      @document = nil
      @stack = []
      @result = nil
    end

    attr_reader :result

    def keys(attributes) = @symbols ? attributes.transform_keys(&:to_sym) : attributes

    def add(node)
      parent = @stack.last || @document
      if parent then parent.nodes << node
      elsif node.is_a?(Element) then @result = node
      else
        # a comment or an instruction outside of an element makes the
        # Document, which drops an element that came before it, as in the gem
        @result = @document = Document.new
        @document.nodes << node
      end
    end

    def instruct(target, attributes, body)
      if target == "xml" && @stack.empty?
        raise SyntaxError, "Prolog must be the first element in an XML document." if @result
        @result = @document = Document.new
        @document.attributes.update(keys(attributes))
      else
        node = Instruct.new(target)
        attributes.empty? ? node.content = body : node.attributes.update(keys(attributes))
        add(node)
      end
    end

    def doctype(text)
      add(DocType.new(text))
    end

    def comment(text) = add(Comment.new(text))
    def cdata(text) = add(CData.new(text))
    def text(text) = add(text)

    def open(name, attributes)
      node = Element.new(name)
      node.attributes.update(keys(attributes))
      add(node)
      @stack.push(node)
    end

    def close = @stack.pop
  end
  private_constant :NodeBuilder

  class HashBuilder # :nodoc:
    Entry = Struct.new(:name, :value, :kind)

    def initialize(options, attributes)
      @options = options
      @attributes = attributes
      @stack = []
      @own = {}.compare_by_identity
    end

    def result = @stack.first&.value

    def instruct(*) = nil
    def doctype(*) = nil
    def comment(*) = nil
    def cdata(text) = (text(text) if @options[:with_cdata])

    def text(text)
      top = @stack.last
      case top.kind
      when nil
        top.value = text
        top.kind = :text
      when :array then top.value << text
      else
        top.value = [top.value, text]
        top.kind = :array
      end
    end

    def open(name, attributes)
      @stack.push(Entry.new(nil, {}, :hash)) if @stack.empty?
      entry = Entry.new(name, nil, nil)
      if @attributes && !attributes.empty?
        entry.value = [attributes.transform_keys { |key| key(key, :attr_key_mod) }]
        entry.kind = :array
        @own[entry.value] = true
      end
      @stack.push(entry)
    end

    def close
      entry = @stack.pop
      parent = @stack.last
      key = key(entry.name, :element_key_mod)
      value = entry.value
      hash = parent.value
      case parent.kind
      when :hash then nil
      when nil
        parent.value = hash = {}
        parent.kind = :hash
      when :array then hash.push(hash = {})
      else
        parent.value = [hash, hash = {}]
        parent.kind = :array
      end
      if !hash.key?(key) then hash[key] = value
      elsif hash[key].is_a?(Array) && !@own.delete(hash[key]) then hash[key] << value
      else
        @own.delete(value)
        hash[key] = [hash[key], value]
      end
    end

    private

    def key(name, mod)
      return @options[mod].call(name) if @options[mod]
      @options[:symbolize_keys] ? name.to_sym : name
    end
  end
  private_constant :HashBuilder

  module_function

  def default_options = @default_options.dup

  def default_options=(options)
    @default_options = Ox.__send__(:__options, options)
  end

  def dump(object, options = {})
    options = Ox.__send__(:__options, options)
    raise ParseError, ":indent must be a Fixnum.\n" unless options[:indent].is_a?(Integer)
    Writer.new(options).dump(object)
  end

  def to_xml(object, options = {}) = dump(object, options)

  def to_file(path, object, options = {})
    File.binwrite(path, dump(object, options))
    nil
  end

  def parse(xml) = load(xml, mode: :generic)

  def load(xml, options = {})
    raise TypeError, "wrong argument type #{xml.nil? ? "nil" : xml.class} (expected String)" unless xml.is_a?(String)
    options = Ox.__send__(:__options, options)
    builder =
      case options[:mode]
      when :hash then HashBuilder.new(options, true)
      when :hash_no_attrs then HashBuilder.new(options, false)
      when nil, :generic then NodeBuilder.new(options)
      else raise NotImplementedError, "Ox.load with mode: #{options[:mode].inspect}"
      end
    Reader.new(xml, options, builder).read
  end

  def load_file(path, options = {}) = load(File.read(path), options)

  %i[parse_obj sax_parse sax_html sax_html_overlay].each do |name|
    define_method(name) { |*| raise NotImplementedError, "Ox.#{name}" }
    module_function name
  end

  def self.__options(options)
    options = @default_options.merge(options)
    options[:mode] = nil if options[:mode] == :nomode
    options
  end
  private_class_method :__options
end
