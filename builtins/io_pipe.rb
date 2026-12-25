# IO.pipe with a block or with encodings: spliced by the parser for a program
# that calls it so, and reached through the analysis' rename
# (desugar_dir_surface). CRuby opens the pair, yields it as one Array, which
# `|r, w|` splats, closes each end it opened when the block ends any way
# (whatever the block put in the Array), and answers the block's value. A
# block argument that is nil when the call runs (`IO.pipe(&b)`) leaves the
# blockless form, which answers the pair. The encodings are the read end's,
# as IO#set_encoding takes them.
class IO
  def self.__sp_pipe_ends(ext = nil, int = nil, **opts)
    pair = IO.pipe
    pair.each(&:binmode) if opts[:binmode]
    pair[0].set_encoding(ext, int, **opts) if ext
    pair
  end

  def self.__sp_pipe(ext = nil, int = nil, **opts)
    pair = __sp_pipe_ends(ext, int, **opts)
    return pair unless block_given?
    r, w = pair
    begin
      yield pair
    ensure
      begin
        r.close
      ensure
        w.close
      end
    end
  end
end
