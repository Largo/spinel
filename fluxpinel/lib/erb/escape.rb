# erb/escape.rb -- written for Fluxpinel: ERB::Escape.html_escape, which is
# a C extension of CRuby (erb/escape.so). The table is that of CGI.escapeHTML.

class ERB
  module Escape
    module Native__
      native_func :html_escape, [:any], :any, "fx_html_escape", blocking: false
    end

    # byte-wise, so a String with malformed bytes is escaped too
    def html_escape(s) = Native__.html_escape(String === s ? s : s.to_s)
    module_function :html_escape
  end
end
