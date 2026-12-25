# redcarpet.so.rb -- a stand-in for the C extension of the redcarpet gem: its
# own Sundown and HTML renderer by ffi_source, and the binding (rc_markdown.c
# and rc_render.c) in Ruby. A method of a renderer that the program writes is
# called back from C.

require "fluxpinel/gem_ext"

module Redcarpet
  module Native # :nodoc:
    # The callbacks in the order of struct sd_callbacks, with the C arguments
    # of each: t for a text, l for the kind of a list, a for the kind of an
    # autolink, c for the alignment of a table cell, n for a number
    CALLBACKS = {
      block_code: "tt", block_quote: "t", block_html: "t", header: "tn", hrule: "", list: "tl", list_item: "tl",
      paragraph: "t", table: "tt", table_row: "t", table_cell: "tc", footnotes: "t", footnote_def: "tn",
      autolink: "ta", codespan: "t", double_emphasis: "t", emphasis: "t", underline: "t", highlight: "t", quote: "t",
      image: "ttt", linebreak: "", link: "ttt", raw_html: "t", triple_emphasis: "t", strikethrough: "t",
      superscript: "t", footnote_ref: "n", entity: "t", normal_text: "t", doc_header: "", doc_footer: ""
    }.freeze
    NAMES = CALLBACKS.keys.freeze
    SPANS = (NAMES.index(:autolink)..NAMES.index(:footnote_ref))

    # A C function for each: it gives its texts and its number to Ruby
    wrappers = NAMES.each_with_index.map do |name, i|
      texts = 0
      number = "0"
      params = ["struct buf *ob"]
      CALLBACKS[name].each_char do |kind|
        if kind == "t"
          texts += 1
          params << "const struct buf *t#{texts}"
        else
          number = "(int)n"
          params << (kind == "a" ? "enum mkd_autolink n" : name.start_with?("footnote") ? "unsigned int n" : "int n")
        end
      end
      given = (1..3).map { |n| n <= texts ? "t#{n}" : "NULL" }.join(", ")
      span = SPANS.cover?(i)
      "static #{span ? "int" : "void"} fx_rc_#{i}(#{params.join(", ")}, void *o) " \
        "{ (void)o; #{"return " if span}fx_rc_call(#{i}, ob, #{given}, #{number}); }"
    end

    ffi_cflags "-I#{Fluxpinel.gem_dir("redcarpet", "ext/redcarpet")}"
    ffi_callback :render_callback, [:int, :long, :long, :long, :long, :long, :long, :int], :binstr
    ffi_source <<~C + wrappers.join("\n") + <<~C
      #include <stdint.h>
      #include <string.h>
      #include "buffer.c"
      #include "stack.c"
      #include "autolink.c"
      #include "houdini_href_e.c"
      #include "houdini_html_e.c"
      #include "markdown.c"
      #include "html.c"
      #include "html_smartypants.c"
      typedef const char *(*fx_rc_cb)(int, long, long, long, long, long, long, int);
      struct fx_rc_opt { struct html_renderopt html; const char *attributes; };
      static fx_rc_cb fx_rc_ruby;
      static struct buf *fx_rc_out;
      static const char *fx_rc_done(struct buf *ob) {
        if (fx_rc_out) bufrelease(fx_rc_out);
        fx_rc_out = ob;
        sp_ffi_bin_len = ob->size;
        return ob->data ? (const char *)ob->data : "";
      }
      const char *fx_rc_bytes(long at, long size) { sp_ffi_bin_len = size; return at ? (const char *)at : ""; }
      static int fx_rc_call(int which, struct buf *ob, const struct buf *a, const struct buf *b, const struct buf *c, int n) {
        const char *s = fx_rc_ruby(which, a ? (long)a->data : 0, a ? (long)a->size : -1, b ? (long)b->data : 0, b ? (long)b->size : -1,
                                   c ? (long)c->data : 0, c ? (long)c->size : -1, n);
        if (!s) return 0;
        bufput(ob, s, sp_ffi_bin_len);
        return 1;
      }
      static void fx_rc_attributes(struct buf *ob, const struct buf *url, void *o) {
        (void)url;
        bufputs(ob, ((struct fx_rc_opt *)o)->attributes);
      }
    C

      static void *const fx_rc_all[] = { #{NAMES.each_index.map { |i| "(void *)fx_rc_#{i}" }.join(", ")} };
      void fx_rc_set(fx_rc_cb cb) { fx_rc_ruby = cb; }
      /* kind: 0 for Base, 1 for HTML, 2 for HTML_TOC; mask: the callbacks that are methods in Ruby */
      const char *fx_rc_render(int kind, long flags, long mask, long extensions, int low, int high, const char *attributes,
                               const char *text, long size) {
        struct sd_callbacks callbacks;
        struct fx_rc_opt options;
        memset(&callbacks, 0, sizeof callbacks);
        memset(&options, 0, sizeof options);
        if (kind == 1) sdhtml_renderer(&callbacks, &options.html, (unsigned)flags);
        if (kind == 2) sdhtml_toc_renderer(&callbacks, &options.html, (unsigned)flags);
        for (size_t i = 0; i < sizeof fx_rc_all / sizeof *fx_rc_all; i++)
          if (mask >> i & 1) ((void **)&callbacks)[i] = fx_rc_all[i];
        if (kind == 2) {
          options.html.toc_data.nesting_bounds[0] = low;
          options.html.toc_data.nesting_bounds[1] = high;
        }
        if (attributes) { options.attributes = attributes; options.html.link_attributes = fx_rc_attributes; }
        struct sd_markdown *md = sd_markdown_new((unsigned)extensions, 16, &callbacks, &options);
        struct buf *ob = bufnew(128);
        sd_markdown_render(ob, (const uint8_t *)text, (size_t)size, md);
        sd_markdown_free(md);
        return fx_rc_done(ob);
      }
      const char *fx_rc_smartypants(const char *text, long size) {
        struct buf *ob = bufnew(128);
        sdhtml_smartypants(ob, (const uint8_t *)text, (size_t)size);
        return fx_rc_done(ob);
      }
    C
    ffi_func :fx_rc_set, [:render_callback], :void
    ffi_func :fx_rc_bytes, [:long, :long], :binstr
    ffi_func :fx_rc_render, [:int, :long, :long, :long, :int, :int, :str, :str, :long], :binstr
    ffi_func :fx_rc_smartypants, [:str, :long], :binstr

    @running = []

    def self.callback(which, a, a_size, b, b_size, c, c_size, number)
      renderer, encoding = @running.last
      name = NAMES[which]
      texts = [[a, a_size], [b, b_size], [c, c_size]]
      args = CALLBACKS[name].each_char.flat_map do |kind|
        case kind
        when "t"
          at, size = texts.shift
          [size < 0 ? nil : fx_rc_bytes(at, size).force_encoding(encoding)]
        when "l" then [number & 1 != 0 ? :ordered : :unordered]
        when "a" then [number == 1 ? :url : :email]
        when "c"
          align = [nil, :left, :right, :center][number & 3]
          renderer.method(:table_cell).arity == 3 ? [align, number & 4 != 0] : [align]
        else [number]
        end
      end
      answer = renderer.__send__(name, *args)
      raise TypeError, "wrong argument type #{answer.class} (expected String)" unless answer.nil? || answer.is_a?(String)
      answer
    end

    def self.render(renderer, extensions, text)
      kind, flags, bounds, attributes = renderer.__settings
      mask = 0
      renderer.__callbacks.each { |i| mask |= 1 << i }
      unless @callback
        @callback = method(:callback)
        fx_rc_set(@callback)
      end
      sync do
        @running.push([renderer, text.encoding])
        begin
          fx_rc_render(kind, flags, mask, extensions, bounds[0], bounds[1], attributes, text, text.bytesize).force_encoding(text.encoding)
        ensure
          @running.pop
        end
      end
    end

    # The C side keeps its answer in statics, and a call lets other threads
    # run: one call at a time, until its answer is a String of Ruby
    LOCK = Mutex.new
    def self.sync
      return yield if LOCK.owned?
      LOCK.synchronize { yield }
    end

    def self.smartypants(text) = sync { fx_rc_smartypants(text, text.bytesize).force_encoding(text.encoding) }

    # As Check_Type and rb_scan_args of a Hash
    def self.hash!(value)
      raise TypeError, "wrong argument type #{value.nil? ? "nil" : value.class} (expected Hash)" unless value.is_a?(Hash)
      value
    end

    def self.flags(options, names) = names.sum { |name, bit| options[name] == true ? bit : 0 }
  end
  private_constant :Native

  module Render
    class Base
      def initialize
        __overload(Base, 0, 0, [1, 6], nil)
        nil
      end

      def __settings = @__settings
      def __callbacks = @__callbacks

      private

      def __overload(base, kind, flags, bounds, attributes)
        if instance_of?(Base)
          raise "The Redcarpet::Render::Base class cannot be instantiated. " \
                "Create an inheriting class instead to implement a custom renderer."
        end
        @__settings = [kind, flags, bounds, attributes].freeze
        names = Native::NAMES
        @__callbacks = instance_of?(base) ? [] : names.each_index.select { |i| respond_to?(names[i]) }
        @options ||= {}
      end
    end

    class HTML < Base
      FLAGS = {
        filter_html: 1 << 0, no_styles: 1 << 1, no_images: 1 << 2, no_links: 1 << 3, safe_links_only: 1 << 5,
        with_toc_data: 1 << 6, hard_wrap: 1 << 7, xhtml: 1 << 8, escape_html: 1 << 9, prettify: 1 << 10
      }.freeze
      private_constant :FLAGS

      def initialize(options = (none = true; {}))
        Native.hash!(options)
        @options = options unless none
        attributes = options[:link_attributes]
        attributes = Native.hash!(attributes).map { |key, value| " #{key}=\"#{value}\"" }.join unless attributes.nil?
        __overload(HTML, 1, Native.flags(options, FLAGS), [0, 0], attributes)
        nil
      end
    end

    class HTML_TOC < Base
      def initialize(options = (none = true; {}))
        Native.hash!(options)
        @options = options unless none
        level = options[:nesting_level]
        bounds = level.respond_to?(:min) && level.respond_to?(:max) ? [level.min, level.max] : [1, level.is_a?(Integer) ? level : 6]
        __overload(HTML_TOC, 2, 1 << 6 | Native.flags(options, escape_html: 1 << 9), bounds, nil)
        nil
      end
    end

    module SmartyPants
      def postprocess(text)
        raise TypeError, "wrong argument type #{text.nil? ? "nil" : text.class} (expected String)" unless text.is_a?(String)
        Native.smartypants(text)
      end

      def self.render(text) = Native.smartypants(text)
    end
  end

  class Markdown
    EXTENSIONS = {}
    private_constant :EXTENSIONS
    dir = Fluxpinel.gem_dir("redcarpet", "ext/redcarpet")
    bits = File.read(File.join(dir, "markdown.h")).scan(/(MKDEXT_\w+)\s*=\s*\(1 << (\d+)\)/).to_h { |name, bit| [name, 1 << bit.to_i] }
    File.read(File.join(dir, "rc_markdown.c")).scan(/CSTR2SYM\("(\w+)"\)\) == Qtrue\)\s*extensions \|= (\w+);/) do |name, bit|
      EXTENSIONS[name.to_sym] = bits.fetch(bit)
    end
    EXTENSIONS.freeze

    def initialize(renderer, options = nil)
      extensions = options.nil? ? 0 : Native.flags(Native.hash!(options), EXTENSIONS)
      renderer = renderer.new if renderer.is_a?(Class)
      raise TypeError, "Invalid Renderer instance given" unless renderer.is_a?(Render::Base)
      extensions |= EXTENSIONS[:fenced_code_blocks] if renderer.is_a?(Render::HTML_TOC)
      renderer.instance_variable_set(:@options, renderer.instance_variable_get(:@options).merge(options)) if options
      @extensions = extensions
      @renderer = renderer
    end

    def render(text)
      raise TypeError, "wrong argument type #{text.nil? ? "nil" : text.class} (expected String)" unless text.is_a?(String)
      text = @renderer.preprocess(text) if @renderer.respond_to?(:preprocess)
      return nil if text.nil?
      html = Native.render(@renderer, @extensions, text)
      html = @renderer.postprocess(html) if @renderer.respond_to?(:postprocess)
      html
    end
  end
end
