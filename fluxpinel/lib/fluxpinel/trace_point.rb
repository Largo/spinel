# trace_point.rb -- TracePoint. The walker (src/trace.c) calls
# TracePoint.__fire__ for each event that an enabled one asks for.
class TracePoint
  module Walker__
    native_func :mask, [:int], :void, "fx_tp_mask"
    native_func :enter, [], :void, "fx_tp_enter"
    native_func :leave, [], :void, "fx_tp_leave"
    native_func :scope_params, [], :any, "fx_tp_scope_params"
    native_func :scope_binding, [], :any, "fx_tp_scope_binding"
  end
  private_constant :Walker__

  # as in src/trace.c
  EVENTS__ = {
    line: 1, class: 2, end: 4, call: 8, return: 16, c_call: 32, c_return: 64, raise: 128, b_call: 256, b_return: 512,
    a_call: 8 | 32 | 256, a_return: 16 | 64 | 512
  }.freeze
  NAMES__ = EVENTS__.first(10).to_h.invert.freeze
  ABSENT__ = %i[thread_begin thread_end fiber_switch script_compiled rescue].freeze
  Event__ = Struct.new(:bit, :path, :lineno, :method_id, :callee_id, :owner, :self, :value, :scope_line)
  private_constant :EVENTS__, :NAMES__, :ABSENT__, :Event__

  @live = []

  class << self
    def new(*events, &blk)
      raise ArgumentError, "must be called with a block" unless blk
      super
    end

    def trace(*events, &blk) = new(*events, &blk).tap(&:enable)

    def stat = {}

    def allow_reentry
      raise RuntimeError, "No need to allow reentrance." unless @live.any?(&:__inside__)
      raise ArgumentError, "no block given" unless block_given?
      Walker__.leave
      begin
        yield
      ensure
        Walker__.enter
      end
    end

    # the last one enabled runs first, as in CRuby
    def __fire__(*event)
      event = Event__.new(*event)
      if event.bit & (32 | 64) != 0
        event.owner = ::Kernel.instance_method(:method).bind_call(event.self, event.callee_id).owner
      end
    rescue NameError
      nil   # the call finds no method
    else
      @live.reverse_each { |tp| tp.__run__(event) }
    ensure
      Walker__.leave
    end

    def __live__(tp, on)
      @live = on ? @live + [tp] : @live.reject { |t| t.equal?(tp) }
      Walker__.mask(@live.inject(0) { |bits, t| bits | t.__bits__ })
    end
  end

  def initialize(*events, &blk)
    @blk = blk
    @now = {}
    @on = false
    @bits = events.inject(0) do |bits, e|
      raise TypeError, "no implicit conversion of #{e.class} into Symbol" unless Symbol === e || String === e
      e = e.to_sym
      raise NotImplementedError, "TracePoint: Fluxpinel has no event #{e}" if ABSENT__.include?(e)
      bits | EVENTS__.fetch(e) { raise ArgumentError, "unknown event: #{e}" }
    end
    @bits = NAMES__.keys.sum if events.empty?
  end

  def __bits__ = @bits
  def __inside__ = @now.key?(Thread.current)

  def __run__(event)
    return if @bits & event.bit == 0
    return if @thread && !@thread.equal?(Thread.current)
    return if @target && !(@target == [event.path, event.scope_line] && event.bit & (32 | 64) == 0)
    return if @target_line && (event.bit != 1 || event.lineno != @target_line)
    before = @now[Thread.current]
    begin
      @now[Thread.current] = event
      @blk.call(self)
    ensure
      before ? @now[Thread.current] = before : @now.delete(Thread.current)
    end
  end

  def enable(target: nil, target_line: nil, target_thread: (none = true; nil))
    was = @on
    raise ArgumentError, "can't nest-enable a targeting TracePoint" if was && (target || target_line)
    raise ArgumentError, "only target_line is specified" if target_line && !target
    raise ArgumentError, "target_line is specified, but line event is not specified" if target_line && @bits & 1 == 0
    if target
      at = target.respond_to?(:source_location) ? target.source_location : nil
      raise ArgumentError, "specified target is not supported" unless at
    end
    unless was
      @target = at && at.first(2)
      @target_line = target_line
      @thread = none ? (block_given? && !target ? Thread.current : nil) : target_thread
      @on = true
      TracePoint.__live__(self, true)
    end
    return was unless block_given?
    begin
      yield
    ensure
      __off__ unless was
    end
  end

  def disable
    was = @on
    __off__ if was
    return was unless block_given?
    begin
      yield
    ensure
      if was
        @on = true
        TracePoint.__live__(self, true)
      end
    end
  end

  def __off__
    @on = false
    TracePoint.__live__(self, false)
  end

  def enabled? = @on

  def __event__ = @now[Thread.current] || raise(RuntimeError, "access from outside")

  def event = NAMES__[__event__.bit]
  def path = __event__.path
  def lineno = __event__.lineno
  def method_id = __event__.method_id
  def callee_id = __event__.callee_id
  def self = __event__.self

  def defined_class = __event__.owner

  def parameters
    event = __event__
    raise RuntimeError, "not supported by this event" if event.bit & (8 | 16 | 32 | 64 | 256 | 512) == 0
    return Walker__.scope_params if event.bit & (32 | 64) == 0
    ::Kernel.instance_method(:method).bind_call(event.self, event.callee_id).parameters
  end

  def return_value = __value__(16 | 64 | 512)
  def raised_exception = __value__(128)
  def binding = __event__.bit & (32 | 64) == 0 ? Walker__.scope_binding : nil

  def __value__(bits)
    event = __event__
    raise RuntimeError, "not supported by this event" if event.bit & bits == 0
    event.value
  end

  def inspect
    event = @now[Thread.current]
    return "#<TracePoint:#{@on ? "enabled" : "disabled"}>" unless event
    name = NAMES__[event.bit]
    at = "#{event.path}:#{event.lineno}"
    case name
    when :line then "#<TracePoint:line #{at}#{" in '#{event.method_id}'" if event.method_id}>"
    when :call, :return, :c_call, :c_return then "#<TracePoint:#{name} '#{event.method_id}' #{at}>"
    else "#<TracePoint:#{name} #{at}>"
    end
  end

  private :__off__, :__event__, :__value__
end
