# The generator of tools/opseq_probe.rb: sequences of operations on one
# container, written as straight-line Ruby with literal operands.
#
#   ruby tools/opseq_gen.rb --list
#   ruby tools/opseq_gen.rb --kind K [--seed S] [--ops N] [--holder H] [--cases C]
#
# (the second form prints the program of C cases, for a look at what a kind
# generates; the probe is the tool to run).
#
# The other probes ask one call a case. The runtime's containers have paths
# only a history reaches: an Integer array whose first elements were shifted
# off and that is then pushed to its capacity, a Hash that lost its newest
# key before it grows, a String that leaves its inline buffer while another
# shares it. A case here is such a history: a container A (and a second one
# B of the same kind, to copy from, concatenate and compare with), made by
# one of its kind's initial values, then N operations drawn from the kind's
# table, each with its result printed (or run as a statement) and the two
# containers printed after it.
#
# CRuby is the model. The generator runs every operation it draws as it draws
# it (the tool's own ruby, by eval, with frozen string literals) and keeps an
# operation only when it raises nothing, leaves the kind's invariant standing
# (an Integer array still holds Integers only, so spinel's static type of the
# container is the one the kind is about) and does not walk the container's
# size away from the size the case is steering to. The sizes steered to are
# the kind's (0, 1, 7 to 9, 15 to 17, .. for an Array: where capacities and
# tables change). Operands may be read off the model's state: an index that
# is in range now, the key inserted last. An operation that raises is kept in
# one case of RAISE_IN (or always, for a template that says `raises: true`),
# rescued where it stands with its exception's class printed.
#
# So a case is total by construction, and it stays a case when operations are
# taken out of it as long as the model still accepts what is left: valid?
# says so, which is what the probe's reduction asks of every candidate.
#
# A kind (tools/opseq_array.rb, opseq_hash.rb, opseq_string.rb) is
#   kind "array_int", family: "array",
#        inits: [["[]", "[]"], ["[3, 1, 2]", "[9]"], ->(g) { [.., ..] }],
#        ops: [...templates...], draws: { "V" => ->(g) { ... }, ... },
#        invariant: ->(a, b) { ... }, measure: ->(a) { a.size }, sizes: [...]
# A template is the source of one operation: `A` and `B` stand for the two
# containers and every other single capital letter for an operand its kind
# draws (`V` a value, `I` an index, `N` a count, ..), each occurrence drawn
# apart. So `"A.insert(I, V)"`, `"B = A.dup"`, `"A.map! { |x| F }"`. A
# template with options is `["A[I] = V", stmt: true, w: 3]`: `stmt` never
# prints its value, `w` is its weight (1), `raises` keeps it when it raises.
# A draw takes the generation's state `g` (g.rng, g.a and g.b the model's
# containers now, g.int, g.pick, g.lit) and answers source text. A template
# names nothing a run may answer differently by right: no object ids, hash
# values, random numbers or times.
#
# A case's containers are held as its holder says, which a probe run varies:
# locals of a method (`local`), instance variables (`ivar`), locals a block
# captures (`block`), globals (`global`), an object's accessors (`attr`) or
# locals of the top level (`top`).

require "timeout"

module OpSeqGen
  class GeneratorError < StandardError; end

  Op = Struct.new(:src, :weight, :stmt, :raises)
  Kind = Struct.new(:name, :family, :inits, :ops, :draws, :invariant, :measure, :sizes, :total)
  # src: an operation with its operands drawn, `A` and `B` still standing for
  # the containers; value: printed with p; rescued: it raises under CRuby
  Step = Struct.new(:op, :src, :value, :rescued)
  Case = Struct.new(:id, :kind, :seed, :holder, :init, :steps) do
    def name = "#{kind.name}-#{seed}-#{holder}"
  end

  KINDS = {}
  HOLDERS = %w[local ivar block global attr top].freeze
  # the sizes an Array or a Hash is steered to
  SIZES = [0, 1, 2, 3, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65].freeze
  # elements (or bytes) past which the model refuses an operation
  LIMIT = 300
  # seconds the model gives one step
  STEP_SECONDS = 0.5
  # one case in RAISE_IN keeps the operations that raise
  RAISE_IN = 4
  # a step's value is printed this often
  VALUE = 0.6
  # an operation that walks away from the size steered to is dropped this often
  STEER = 0.7

  def self.kind(name, family:, inits:, ops:, draws:, invariant:, measure: ->(a) { a.size }, sizes: SIZES)
    raise GeneratorError, "kind #{name} defined twice" if KINDS.key?(name)
    table = ops.map do |o|
      src, opt = o.is_a?(Array) ? o : [o, {}]
      unknown = opt.keys - %i[stmt w raises]
      raise GeneratorError, "#{name}: #{src}: unknown option #{unknown.first}" unless unknown.empty?
      (letters(src) - draws.keys).each { |l| raise GeneratorError, "#{name}: #{src}: no draw for #{l}" }
      Op.new(src, opt.fetch(:w, 1), opt.fetch(:stmt, false) || !expression?(src), opt.fetch(:raises, false))
    end
    dup = table.map(&:src).tally.find { |_, n| n > 1 }
    raise GeneratorError, "kind #{name}: #{dup[0]} twice" if dup
    KINDS[name] = Kind.new(name, family, inits, table, draws, invariant, measure, sizes, table.sum(&:weight))
  end

  # Whether a template can stand as the argument of p: one expression, no
  # assignment to a variable (an element's assignment can).
  def self.expression?(src)
    !src.match?(/;|\b(?:if|unless|while|until|rescue|do)\b|\A[a-zA-Z_$@]\w*(?:\s*,\s*\w+)*\s*(?:[-+*\/|&^%]|<<|>>|\|\||&&)?=(?![=~>])/)
  end

  # What a draw sees: the random numbers of the case and the model's containers.
  class Gen
    attr_reader :rng
    attr_accessor :a, :b

    def initialize(rng) = @rng = rng
    def int(range) = @rng.rand(range)
    def pick(list) = list[@rng.rand(list.size)]
    def chance(p) = @rng.rand < p
    # a value of the model as a literal
    def lit(v) = v.inspect
  end

  # The containers of a case under CRuby: locals `a` and `b` of a binding
  # the steps are evaluated in, as the program's method evaluates them.
  class Model
    def initialize(init)
      @bind = Object.new.instance_eval { binding }
      run("a = nil; b = nil")
      run("a = #{init[0]}\nb = #{init[1]}")
    end

    # A step that does not end (a walk of an array that grows it) is none.
    def run(src)
      Timeout.timeout(STEP_SECONDS) { eval("# frozen_string_literal: true\n#{src}", @bind, "(opseq)", 0) } # rubocop:disable Security/Eval
    rescue Timeout::Error
      raise GeneratorError, "#{src}: no answer after #{STEP_SECONDS}s"
    end
    def a = @bind.local_variable_get(:a)
    def b = @bind.local_variable_get(:b)

    # Runs a step; answers the class of what it raised, else nil. Its value
    # is asked for as the program asks: inspected when the step prints it.
    def step(src, value)
      v = run(OpSeqGen.subst(src, "a", "b"))
      raise GeneratorError, "#{src}: its value is too long to print" if value && v.inspect.size > 16 * LIMIT
      nil
    rescue GeneratorError
      # the model's own word (no answer in time, a value too long): no step
      raise
    rescue StandardError => e
      e.class
    rescue SystemStackError, NoMemoryError, ScriptError => e
      # nothing a case can keep, also not rescued
      raise GeneratorError, "#{src}: #{e.class}"
    end

    # step, for a step that may be one no case keeps: such a one answers :unfit
    def try(src, value)
      step(src, value)
    rescue GeneratorError
      :unfit
    end
  end

  # `src` with the block's answer for each stretch outside its string
  # literals: a capital letter in one ("C*", a pack format) is itself.
  STRING = /"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'/
  def self.outside_strings(src)
    out = +""
    rest = src
    while (m = rest.match(STRING))
      out << yield(m.pre_match) << m[0]
      rest = m.post_match
    end
    out << yield(rest)
  end

  # A capital letter that stands for a container or a draw: not the name of a
  # Symbol a draw wrote (`:A`, a key of the state) and not a regexp's escape
  # (`/\X/`).
  CONTAINER = /(?<![:\\])\b[AB]\b/
  DRAW = /(?<![:\\])\b[C-Z]\b/

  def self.letters(src)
    found = []
    outside_strings(src) { |s| found.concat(s.scan(DRAW)) && s }
    found.uniq
  end

  def self.subst(src, a, b) = outside_strings(src) { |s| s.gsub(CONTAINER) { |m| m == "A" ? a : b } }

  def self.realize(op, kind, g)
    outside_strings(op.src) { |s| s.gsub(DRAW) { |l| kind.draws.fetch(l).call(g).to_s } }
  end

  def self.pick_op(kind, rng)
    n = rng.rand(kind.total)
    kind.ops.find { |o| (n -= o.weight).negative? }
  end

  # Whether the model's state is one the kind is about.
  def self.sound?(kind, model)
    a = model.a
    b = model.b
    kind.invariant.call(a, b) && kind.measure.call(a) <= LIMIT && kind.measure.call(b) <= LIMIT &&
      a.inspect.size <= 8 * LIMIT && b.inspect.size <= 8 * LIMIT
  rescue StandardError
    false
  end

  def self.replay(c_init, steps)
    m = Model.new(c_init)
    steps.each { |s| m.step(s.src, s.value) }
    m
  end

  # The case of `kind` and `seed`: `nops` steps (fewer when the kind's
  # table runs dry on the state it reached).
  def self.generate(kind, seed, nops, holder: "local", id: 1)
    rng = Random.new(seed * 1_000_003 + kind.name.sum)
    g = Gen.new(rng)
    init = kind.inits[rng.rand(kind.inits.size)]
    init = init.call(g) if init.respond_to?(:call)
    model = Model.new(init)
    raise GeneratorError, "#{kind.name}: its initial value #{init.inspect} breaks its invariant" unless sound?(kind, model)
    raising = (rng.rand(RAISE_IN)).zero?
    target = kind.sizes[rng.rand(kind.sizes.size)]
    steps = []
    tries = 0
    while steps.size < nops && tries < nops * 30
      tries += 1
      target = kind.sizes[rng.rand(kind.sizes.size)] if rng.rand(12).zero?
      op = pick_op(kind, rng)
      g.a = model.a
      g.b = model.b
      src = begin
        realize(op, kind, g)
      rescue StandardError => e
        raise GeneratorError, "#{kind.name}: #{op.src}: its draw raised #{e.class}: #{e.message}"
      end
      value = !op.stmt && rng.rand < VALUE
      before = kind.measure.call(model.a)
      raised = model.try(src, value)
      keep = if raised == :unfit then false
             elsif raised then op.raises || raising
             else true
             end
      keep &&= sound?(kind, model)
      if keep && !raised
        after = kind.measure.call(model.a)
        keep = false if (after - target).abs > (before - target).abs && rng.rand < STEER
      end
      if keep
        steps << Step.new(op.src, src, value, !raised.nil?)
      else
        model = replay(init, steps)
      end
    end
    Case.new(id, kind, seed, holder, init, steps)
  end

  # Whether `steps` (a part of a case's) are still a case of its kind: every
  # step raises exactly when it is written as raising, and the invariant holds
  # after each.
  def self.valid?(c, steps = c.steps)
    m = Model.new(c.init)
    return false unless sound?(c.kind, m)
    steps.all? do |s|
      raised = m.step(s.src, s.value)
      raised.nil? != s.rescued && sound?(c.kind, m)
    end
  rescue GeneratorError
    false
  end

  # How a holder names the containers of case `id`, and what stands around
  # the steps: [a, b, lines before, lines after, indent].
  def self.frame(holder, id)
    case holder
    when "local" then ["a", "b", ["def opseq_#{id}"], ["end"], "  "]
    when "ivar"
      ["@a", "@b", ["class OpSeq#{id}", "  def run"], ["  end", "end", "def opseq_#{id} = OpSeq#{id}.new.run"], "    "]
    when "block" then ["a", "b", ["def opseq_#{id}"], ["end"], "  "]
    when "global" then ["$opseq_a#{id}", "$opseq_b#{id}", ["def opseq_#{id}"], ["end"], "  "]
    when "attr"
      ["o.a", "o.b", ["class OpSeq#{id}", "  attr_accessor :a, :b", "end", "def opseq_#{id}", "  o = OpSeq#{id}.new"],
       ["end"], "  "]
    when "top" then ["a#{id}", "b#{id}", ["begin"], [], "  "]
    else raise GeneratorError, "no holder #{holder}"
    end
  end

  def self.step_lines(c, k, s, a, b)
    body = subst(s.src, a, b)
    line = s.value ? "p(#{body})" : body
    line = "begin; #{line}; rescue StandardError => e; puts \"! \#{e.class}\"; end" if s.rescued
    ["puts \"##{c.id}.#{k}\"", line, "p #{a}", "p #{b}"]
  end

  # The lines of one case: its definition and the call that runs it. A line
  # `#<id>.<k>` goes before step k's, `#<id>` before the first and `#<id>
  # end` after the last, so a line of a run's output names its step. `steps`
  # may be a part of the case's.
  def self.case_lines(c, steps = c.steps)
    a, b, head, tail, ind = frame(c.holder, c.id)
    body = ["#{a} = #{c.init[0]}", "#{b} = #{c.init[1]}"]
    ops = steps.each_with_index.flat_map { |s, k| step_lines(c, k, s, a, b) }
    if c.holder == "block"
      body << "[0].each do |_|"
      body.concat(ops.map { |l| "  #{l}" })
      body << "end"
    else
      body.concat(ops)
    end
    rescue_lines = ["rescue StandardError => e", "  puts \"##{c.id} ! \#{e.class}\"", "end", "puts \"##{c.id} end\""]
    if c.holder == "top"
      ["puts \"##{c.id}\"", *head, *body.map { |l| ind + l }, *rescue_lines]
    else
      [*head, *body.map { |l| ind + l }, *tail,
       "puts \"##{c.id}\"", "begin", "  opseq_#{c.id}", *rescue_lines]
    end
  end

  # One program of `cases`; `parts` gives a case other steps than its own.
  def self.program(cases, parts = {})
    lines = ["# opseq_probe: #{cases.map(&:name).join(' ')}", "STDOUT.sync = true"]
    cases.each { |c| lines.concat(case_lines(c, parts.fetch(c.id, c.steps))) }
    lines.join("\n") + "\n"
  end

  def self.load_kinds
    %w[opseq_array opseq_hash opseq_string].each do |f|
      path = File.join(__dir__, f + ".rb")
      require path if File.exist?(path)
    end
  end

  def self.main(argv)
    load_kinds
    opt = { seed: 1, ops: 40, holder: "local", cases: 1 }
    until argv.empty?
      case (a = argv.shift)
      when "--list"
        KINDS.each_value { |k| puts "#{k.name} (#{k.family}): #{k.ops.size} operations, #{k.inits.size} initial values" }
        return 0
      when "--kind" then opt[:kind] = argv.shift
      when "--seed" then opt[:seed] = Integer(argv.shift)
      when "--ops" then opt[:ops] = Integer(argv.shift)
      when "--cases" then opt[:cases] = Integer(argv.shift)
      when "--holder" then opt[:holder] = argv.shift
      else raise GeneratorError, "unknown option #{a}"
      end
    end
    kind = KINDS[opt[:kind]] or raise GeneratorError, "no kind #{opt[:kind].inspect} (--list names them)"
    cases = Array.new(opt[:cases]) { |i| generate(kind, opt[:seed] + i, opt[:ops], holder: opt[:holder], id: i + 1) }
    print program(cases)
    0
  rescue GeneratorError => e
    warn "opseq_gen: #{e.message}"
    4
  end
end

exit OpSeqGen.main(ARGV) if $PROGRAM_NAME == __FILE__
