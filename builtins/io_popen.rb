# IO.popen, spliced by the parser for a program that calls it, and reached
# through the analysis' rename (desugar_io_popen_block). CRuby runs the
# command with its stdout on a pipe (a read mode), its stdin (a write mode)
# or both (a mode of both, "r+"), and answers the program's end, whose close
# waits for the child, so `$?` is the command's status once it is closed. With
# a block the end is yielded and closed after it. A mode of both talks to the
# child through one connected stream pair, whose #close_write is the child's
# EOF. The encodings a mode or the keywords name are the pipe's.
class IO
  def self.__sp_fd_number(x)
    x == :in ? 0 : x == :out ? 1 : x == :err ? 2 : x.is_a?(Integer) ? x : x.is_a?(IO) ? x.fileno : nil
  end

  def self.__sp_popen(*a, **opts)
    io = __sp_popen_io(*a, **opts)
    begin
      yield io
    ensure
      io.close
    end
  end

  def self.__sp_popen_io(*a, **opts)
    # IO.popen([env,] cmd, mode = "r", **opts)
    env0 = a.first.is_a?(Hash) ? a.shift : nil
    unless a.size == 1 || a.size == 2
      raise ArgumentError, "wrong number of arguments (given #{a.size + (env0 ? 1 : 0)}, expected 1..3)"
    end
    cmd = a[0]
    mode = a[1] || "r"
    mode = opts.delete(:mode) if opts.key?(:mode)
    if mode.is_a?(Integer)
      # File::RDONLY / WRONLY / RDWR flags, as CRuby's popen takes them
      # (File::BINARY, where the platform has one, is the "b")
      acc = mode & (File::RDONLY | File::WRONLY | File::RDWR)
      access = acc == File::RDWR ? "r+" : acc == File::WRONLY ? "w" : "r"
      access += "b" if File::BINARY != 0 && mode & File::BINARY != 0
      enc = nil
    else
      access, enc = mode.split(":", 2)
    end
    bin = opts.delete(:binmode)
    text = opts.delete(:textmode)
    # the encodings and what converts, as File.open takes them
    conv = {}
    %i[encoding external_encoding internal_encoding invalid undef replace xml
       newline universal_newline crlf_newline cr_newline lf_newline].each do |k|
      conv[k] = opts.delete(k) if opts.key?(k)
    end
    unless %w[r w rb wb rt wt r+ w+ rb+ wb+ r+b w+b rt+ wt+ r+t w+t].include?(access)
      raise ArgumentError, "invalid access mode #{access}"
    end
    both = access.include?("+")
    writes = access.start_with?("w") && !both
    raise ArgumentError, "textmode specified twice" if access.include?("t") && !text.nil?
    text = true if access.include?("t")
    raise ArgumentError, "both textmode and binmode specified" if access.include?("b") ? !text.nil? : text && (bin || access.include?("t") && !bin.nil?)
    raise ArgumentError, "binmode specified twice" if access.include?("b") && !bin.nil?
    # (a text mode reads CRLF as "\n", where no option says what else)
    lines = %i[newline universal_newline crlf_newline cr_newline lf_newline].any? { |k| !conv[k].nil? }
    conv[:universal_newline] = true if text && !writes && !lines
    # an Array command may lead with an env Hash and end with an options Hash
    args = cmd.is_a?(Array) ? cmd.dup : [cmd]
    env = args.first.is_a?(Hash) ? args.shift : nil
    env = env ? env0.merge(env) : env0 if env0
    if args.last.is_a?(Hash)
      inner = args.pop
      given = []
      opts.each_key { |k| (k.is_a?(Array) ? k : [k]).each { |x| given << __sp_fd_number(x) } }
      inner.each_key do |k|
        (k.is_a?(Array) ? k : [k]).each do |x|
          n = __sp_fd_number(x)
          if n.nil?
            raise ArgumentError, "#{x} option specified twice" if x.is_a?(Symbol) && opts.key?(x)
          elsif given.include?(n)
            raise ArgumentError, "fd #{n} specified twice"
          end
        end
      end
      opts = inner.merge(opts)
    end
    # the pipe is the command's stdin (or stdout, or both): an option for
    # that descriptor too is CRuby's ArgumentError, before anything is opened
    taken = both ? [0, 1] : [writes ? 0 : 1]
    opts.each_key do |k|
      (k.is_a?(Array) ? k : [k]).each do |x|
        n = __sp_fd_number(x)
        raise ArgumentError, "fd #{n} specified twice" if taken.include?(n)
      end
    end
    if both
      io, child = Process.__sp_popen_duplex
    else
      r, w = Process.__sp_popen_pipe
      child, io = writes ? [r, w] : [w, r]
    end
    pid = begin
      # (the mode and the encodings first: what they refuse starts nothing)
      io.sync = true if writes || both
      io.binmode if bin || access.include?("b")
      Process.__sp_popen_mode(io, enc, conv.empty? ? nil : conv)
      if both
        env ? Process.spawn(env, *args, in: child, out: child, **opts) : Process.spawn(*args, in: child, out: child, **opts)
      elsif env
        writes ? Process.spawn(env, *args, in: child, **opts) : Process.spawn(env, *args, out: child, **opts)
      else
        writes ? Process.spawn(*args, in: child, **opts) : Process.spawn(*args, out: child, **opts)
      end
    rescue Exception
      # (any failure to start it: a redirect it refuses too)
      io.close
      child.close
      raise
    end
    child.close
    # (the handle the close reaps the child through, as an IO)
    Process.__sp_popen_attach(io, pid)
  end
end
