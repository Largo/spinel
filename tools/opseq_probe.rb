# Operation sequence probe: histories of one Array, Hash or String, CRuby
# against spinel, in several ways of running.
#
#   ruby tools/opseq_probe.rb [--kinds K,..] [--seed S] [--cases N] [--ops N]
#        [--holders H,..] [--modes M,..] [--batch B] [--jobs J] [--reduce R]
#        [--budget BUILDS] [--timeout SEC] [--out DIR] [--keep] [--list]
#
# The other probes ask one call a case; the state a container reaches after
# many is what its fast paths depend on (a shifted Integer array pushed to
# its capacity, a Hash that lost its newest key before it grows, a String
# leaving its inline buffer). tools/opseq_gen.rb writes such histories:
# for each kind of container (--kinds, a name or a family: array, hash,
# string; --list names them) N cases (--cases) of N operations (--ops) from
# seeds S, S+1, .. (--seed), every operation followed by the two containers
# of the case. CRuby is the model while a case is generated, so a case
# raises nothing it does not rescue and keeps its kind's types.
#
# The cases are packed --batch to a program. A program is run under ruby
# (RUBY, or the ruby running the tool, with --enable-frozen-string-literal)
# and built by spinel (SPINEL, default bin/spinel), and the binary is run
# once for each mode of --modes (default plain,gcstress):
#   plain     as it is
#   gcstress  SPINEL_GC_STRESS=2 SPINEL_GC_VERIFY=1: a collection at every
#             allocation, what dies poisoned, a freed slot the mark reaches
#             reported
#   gcgen     SPINEL_GC_MINOR=1 SPINEL_GC_VERIFY_GEN=1 SPINEL_GC_STRESS=1: the
#             generational collector with its check of the write barrier
#   asan      another build: the program's C and the runtime under
#             AddressSanitizer and UBSan (make opseq-probe-san, which hands
#             the tool the flags and archives of rt-san-check), run with
#             SPINEL_GC_SLAB=0 SPINEL_GC_STRESS=1, so that every block is a
#             malloc with red zones and is freed early
# Every mode answers to CRuby's output. The holders (--holders, default all:
# local, ivar, block, global, attr, top) are how a case keeps its
# containers; the cases of a run take them in turn.
#
# A step whose lines differ is a finding, named by its first step that
# differs, in the first mode that shows it:
#   output-diff      another value or another state of a container
#   wrong-exception  spinel raises where ruby does not, does not where ruby
#                    does, or raises another class
#   crash, timeout   the program dies or does not end in that step
#   gc-root, gc-barrier  the collector's own checks report (gcstress, gcgen)
#   sanitizer        a report of the sanitizers (asan)
#   link-error       spinel's C does not build
#   compiler-failure spinel fails without naming a construct
#   compile-error    spinel refuses the step, naming it: the `refused` tier,
#                    listed and not counted as wrong
# A step spinel refuses, or whose C does not build, is named by the line of
# the diagnostic; it is taken out of its case (the case is cut there when
# the model does not accept the rest without it) and the program is built
# again, so one refusal does not hide the other steps.
#
# The findings fall in families by label, kind of container and the
# operation at the first difference. --reduce R (default 1) findings of
# each family, shortest first, are reduced by taking operations out
# (ddmin): a candidate is kept when the model still accepts it and it
# still differs in the same way at the same operation, so a reduction does
# not walk to another bug. A reduction stops after --budget builds
# (default 60).
#
# Output, under DIR (default build/opseq-probe; the tool writes only its own
# files there): summary.txt (the run, the findings by tier and label, the
# families with their counts and smallest case, the refused operations) and
# <label>/<case>.rb, the reduced case as a program of its own with ruby's
# lines and spinel's at the step in a comment, the case as it was found
# beside it (<case>.full.rb).
#
# A probe to run by hand, like the others: not a gate. Run it with the ruby
# whose answers spinel follows (4.0).
#
# Exit status: 0 no wrong answer, 1 at least one, 4 the tool's own error.

require "fileutils"
require "rbconfig"
require "tmpdir"
require_relative "opseq_gen"
require_relative "probe_common"

module OpSeqProbe
  NAME = "opseq_probe".freeze
  WRONG = %w[output-diff wrong-exception crash timeout gc-root gc-barrier sanitizer link-error compiler-failure].freeze
  REFUSED = %w[compile-error].freeze
  MODES = {
    "plain" => {},
    "gcstress" => { "SPINEL_GC_STRESS" => "2", "SPINEL_GC_VERIFY" => "1" },
    "gcgen" => { "SPINEL_GC_MINOR" => "1", "SPINEL_GC_VERIFY_GEN" => "1", "SPINEL_GC_STRESS" => "1" },
    "asan" => { "SPINEL_GC_SLAB" => "0", "SPINEL_GC_STRESS" => "1" },
  }.freeze
  # how much longer than plain a mode may run
  SLOWER = { "plain" => 1, "gcstress" => 20, "gcgen" => 10, "asan" => 20 }.freeze
  # differences docs/limitations.md describes as the answer on purpose:
  # [label, operation, kind of container, what it cites]
  DOCUMENTED = [].freeze
  REFUSAL = /^spinel: (?:(?:\S+\.rb:\d+: )?unsupported |\S+\.rb:\d+: .* is not supported)/
  TALLY = /\d+ refusals?, nothing written/

  # where: the first step that differs (nil: none named); op: its
  # operation's template; want and got: the lines of that step
  Finding = Struct.new(:c, :mode, :label, :where, :op, :detail, :want, :got, :steps, :note) do
    def family = [label, c.kind.name, op.to_s]
    def tier = REFUSED.include?(label) ? "refused" : (documented ? "documented" : "wrong")
    def documented = DOCUMENTED.find { |l, o, k, _| l == label && o === op.to_s && k === c.kind.name }
  end

  # The lines of a run by case and step: {id => {steps: {k => [lines]},
  # ended: whether its last line came}}. The lines before a case's first
  # step are its step -1.
  def self.parse(text)
    cases = Hash.new { |h, k| h[k] = { steps: Hash.new { |hh, kk| hh[kk] = [] }, ended: false } }
    id = nil
    k = -1
    text.each_line(chomp: true) do |l|
      if (m = l.match(/\A#(\d+)\z/))
        id = m[1].to_i
        k = -1
        cases[id]
      elsif (m = l.match(/\A#(\d+)\.(\d+)\z/))
        id = m[1].to_i
        k = m[2].to_i
        cases[id][:steps][k]
      elsif (m = l.match(/\A#(\d+) end\z/))
        cases[m[1].to_i][:ended] = true
        id = nil
      elsif id
        cases[id][:steps][k] << l
      end
    end
    cases
  end

  # Jobs on `jobs` threads; a job may add more.
  class Pool
    def initialize(jobs, what)
      @jobs = jobs
      @what = what
      @queue = []
      @lock = Mutex.new
      @cond = ConditionVariable.new
      @active = 0
      @done = 0
      @failed = nil
    end

    def add(&job)
      @lock.synchronize do
        @queue << job
        @cond.signal
      end
    end

    def run
      Array.new(@jobs) do
        Thread.new do
          loop do
            job = @lock.synchronize do
              @cond.wait(@lock) while @queue.empty? && @active.positive?
              break nil if @queue.empty? || @failed
              @active += 1
              @queue.shift
            end
            break unless job
            begin
              job.call
            rescue StandardError, ScriptError => e
              @lock.synchronize { @failed ||= e }
            ensure
              @lock.synchronize do
                @active -= 1
                @done += 1
                $stderr.print "\r#{@done} #{@what}, #{@queue.size} queued " if $stderr.tty?
                @cond.broadcast
              end
            end
          end
        end
      end.each(&:join)
      $stderr.puts if $stderr.tty?
      raise @failed if @failed
    end
  end

  class Probe
    attr_reader :findings, :refused, :ran, :lock, :dropped
    attr_accessor :pool

    def initialize(spinel, ruby, work, timeout, keep, modes, san)
      @spinel = spinel
      @ruby = ruby
      @work = work
      @timeout = timeout
      @keep = keep
      @modes = modes
      @san = san
      @lock = Mutex.new
      @seq = 0
      @findings = []
      @ran = { cases: 0, steps: 0, builds: 0 }
      @dropped = []
    end

    def scratch(tag)
      n = @lock.synchronize { @seq += 1 }
      File.join(@work, "#{tag}#{n}")
    end

    # every file of a program is its base and an extension: `p1*` would
    # take p10's too, while that one is still built or run
    def clean(base)
      Dir.glob(base + ".*").each { |f| FileUtils.rm_rf(f) } unless @keep
    end

    def count(key, n = 1) = @lock.synchronize { @ran[key] += n }

    # CRuby's lines for the program at `base`.rb, by case; nil when ruby does
    # not answer it (the generator's model answered it, so the tool is wrong).
    def expected(base)
      status, timed_out = ProbeCommon.run_timed([@ruby, "--enable-frozen-string-literal", base + ".rb"], @timeout * 4,
                                                base + ".want", base + ".rerr")
      return nil if timed_out || !status.success?
      OpSeqProbe.parse(OpSeqProbe.read(base + ".want"))
    end

    # Builds `base`.rb for `mode`'s kind of build. Answers [binary, nil] or
    # [nil, [label, detail, lines the diagnostics name]].
    def build(base, mode, check_only = false)
      count(:builds)
      san = mode == "asan"
      out = san ? base + ".san.bin" : base + ".bin"
      log = out + ".build"
      argv = if san then [@spinel, "-c", base + ".rb", "-o", base + ".san.c"]
             else [@spinel, *(check_only ? ["--cc=cc -fsyntax-only"] : []), base + ".rb", "-o", out]
             end
      status, timed_out = ProbeCommon.run_timed(argv, 900, log, log)
      text = OpSeqProbe.read(log)
      if !timed_out && status.success? && san && !check_only
        cc = [*@san[:cc], *@san[:cflags]]
        c1 = [*cc, "-I" + File.join(@san[:root], "lib"), "-c", base + ".san.c", "-o", base + ".san.o"]
        c2 = [*cc, base + ".san.o", *@san[:objs], @san[:lib], *@san[:ldflags], "-lm", "-o", out]
        [c1, c2].each do |cmd|
          status, timed_out = ProbeCommon.run_timed(cmd, 900, log, log)
          text = OpSeqProbe.read(log)
          break if timed_out || !status.success?
        end
        text = "C compilation failed\n" + text unless !timed_out && status.success?
      end
      return [out, nil] if !timed_out && status.success?
      label = if !timed_out && status.signaled? then "compiler-failure"
              elsif text.include?("C compilation failed") then "link-error"
              elsif text.match?(REFUSAL) || text.match?(TALLY) then "compile-error"
              else "compiler-failure"
              end
      refusal = text.match?(TALLY) ? /^spinel: (?:\S+\.rb:\d+: |unsupported )/ : REFUSAL
      named = text.lines.select { |l| l.include?("error:") || l.match?(refusal) }
      first = named.first
      first ||= if timed_out then "spinel ran past 900s"
                elsif status.signaled? then "spinel died of SIG#{Signal.signame(status.termsig)}"
                else text.lines.last.to_s
                end
      at = named.filter_map do |l|
        m = l.match(/\A(?:spinel: )?(\S+\.rb):(\d+):/)
        [m[2].to_i, l.strip] if m && File.basename(m[1]) == File.basename(base + ".rb")
      end
      [nil, [label, first.strip.sub(/\A(?:spinel: )?\S+\.rb:\d+: /, ""), at]]
    end

    # One run of a binary: [lines by case, how it ended, stderr]. How it
    # ended: nil, "timeout" or "SIG..".
    def run(bin, mode, base)
      out = "#{base}.#{mode}.out"
      err = "#{base}.#{mode}.err"
      env = MODES.fetch(mode).dup
      if mode == "asan"
        # rt_san_check.sh's options, with the reports written where the
        # program writes its lines: a report then stands in its step
        env["ASAN_OPTIONS"] = "halt_on_error=0:detect_leaks=0:allocator_may_return_null=1:detect_stack_use_after_return=0:" \
                              "handle_segv=0:handle_sigbus=0:use_sigaltstack=0:log_path=stdout"
        env["UBSAN_OPTIONS"] = "print_stacktrace=1:report_error_type=1:log_path=stdout"
      end
      status, timed_out = OpSeqProbe.run_env(env, [bin], @timeout * SLOWER.fetch(mode), out, err)
      ended = if timed_out then "timeout"
              elsif status.signaled? then "SIG#{Signal.signame(status.termsig)}"
              elsif !status.success? then "exit #{status.exitstatus}"
              end
      text = OpSeqProbe.read(out)
      text = OpSeqProbe.reports(text) if mode == "asan"
      [OpSeqProbe.parse(text), ended, OpSeqProbe.read(err)]
    end

    # The finding of case `c` in one run, or nil: `want` and `got` are its
    # lines (OpSeqProbe.parse), `ended` how the run ended when this case is
    # the one it stopped in.
    def judge(c, steps, mode, want, got, ended, stderr)
      # the run ended in the last step it wrote a line of: a step before it
      # that differs is its own difference, not the crash that came later
      last = got[:steps].keys.max
      steps.each_index do |k|
        w = want[:steps][k]
        g = got[:steps].key?(k) ? got[:steps][k] : nil
        next if g == w
        at_end = last.nil? || k >= last
        label, detail = OpSeqProbe.difference(w, g, at_end ? ended : nil, at_end ? stderr : "")
        return Finding.new(c, mode, label, k, steps[k].op, detail, w, g || [], steps)
      end
      # the lines outside the steps: an exception no step rescued
      w = want[:steps].fetch(-1, [])
      g = got[:steps].fetch(-1, [])
      if g != w || !got[:ended]
        label, detail = OpSeqProbe.difference(w, got[:ended] ? g : nil, ended, stderr)
        return Finding.new(c, mode, label, nil, nil, detail, w, g, steps)
      end
      nil
    end

    # Runs the cases of one program in every mode and records what differs.
    # `parts` gives a case other steps than its own (those left when a
    # refused step was taken out). Answers the findings.
    def check(cases, parts = {})
      return [] if cases.empty?
      base = scratch("p")
      found = []
      File.write(base + ".rb", OpSeqGen.program(cases, parts))
      want = expected(base)
      raise OpSeqGen::GeneratorError, "ruby does not answer #{base}.rb (#{cases.map(&:name).join(' ')})" unless want
      left = cases.dup
      again = []
      @modes.group_by { |m| m == "asan" }.each_value do |modes|
        bin, failure = build(base, modes.first)
        unless bin
          found.concat(unbuilt(cases, parts, base, failure, modes))
          next
        end
        modes.each do |mode|
          f, unreached = run_cases(cases, left, parts, mode, bin, base, want)
          found.concat(f)
          # a case one mode did not reach is asked again in every mode, once
          again.concat(unreached)
          left -= found.map(&:c) + unreached
        end
      end
      clean(base)
      @pool.add { record(check(again, parts)) } unless again.empty?
      found
    end

    # One run of the binary of `all` in `mode`, judged for `cases` (those of
    # `all` no earlier mode has a finding for or left unanswered). A run that
    # stops in a case leaves the ones after it unanswered: those are to be
    # asked again in a program without it. Answers the findings and them.
    def run_cases(all, cases, parts, mode, bin, base, want)
      found = []
      got, ended, stderr = run(bin, mode, base)
      stopped = nil
      unreached = []
      all.each do |c|
        mine = got.key?(c.id) ? got[c.id] : { steps: {}, ended: false }
        asked = cases.include?(c)
        if stopped && !mine[:ended]
          unreached << c if asked
          next
        end
        # the run stopped in the first case it did not end
        here = ended && stopped.nil? && !mine[:ended]
        stopped = c if here
        next unless asked
        f = judge(c, parts.fetch(c.id, c.steps), mode, want[c.id], mine, here ? ended : nil, here ? stderr : "")
        found << f if f
      end
      if ended && stopped.nil? && found.empty? && !cases.empty?
        # every case answered and the run still ended badly
        c = cases.last
        label, detail = OpSeqProbe.difference([], nil, ended, stderr)
        found << Finding.new(c, mode, label, nil, nil, detail, [], [], parts.fetch(c.id, c.steps))
      end
      found.concat(reported(cases - unreached, parts, mode, stderr)) if found.none? { |f| GC_LABELS.include?(f.label) }
      [found, unreached]
    end

    # A check of the collector that reports and lets the program run on (the
    # generational ones) names no case and no step. The report is the
    # finding of a program's one case; a program of several is asked again
    # in halves, and where no half reports, it is the finding of the last
    # case, which then stands for all of them.
    def reported(cases, parts, mode, stderr)
      label, detail = OpSeqProbe.gc_report(stderr)
      return [] unless label && !cases.empty?
      c = cases.last
      return [Finding.new(c, mode, label, nil, nil, detail, [], [], parts.fetch(c.id, c.steps))] if cases.size == 1
      found = cases.each_slice((cases.size + 1) / 2).flat_map { |half| check(half, parts) }
      return found if found.any? { |f| f.label == label }
      found << Finding.new(c, mode, label, nil, nil, "#{detail} (only with the #{cases.size} cases #{cases.map(&:name).join(' ')} in one program)",
                           [], [], parts.fetch(c.id, c.steps))
    end

    # A program that does not build: the steps its diagnostics name are
    # findings and are taken out, and what is left is asked again; a failure
    # that names none is split to the case that carries it.
    def unbuilt(cases, parts, base, failure, modes)
      label, detail, at = failure
      lines = OpSeqProbe.read(base + ".rb").lines(chomp: true)
      named = at.filter_map do |n, text|
        where = OpSeqProbe.step_at(lines, n)
        where && [*where, text]
      end.uniq { |id, k, _| [id, k] }
      found = []
      if named.empty?
        if cases.size > 1
          cases.each_slice((cases.size + 1) / 2) { |half| @pool.add { record(check(half, parts)) } }
        else
          c = cases.first
          found << Finding.new(c, modes.first, label, nil, nil, detail, [], [], parts.fetch(c.id, c.steps))
        end
        return found
      end
      again = parts.dup
      rest_cases = cases.dup
      named.group_by(&:first).each do |id, hits|
        c = cases.find { |x| x.id == id } or next
        steps = parts.fetch(id, c.steps)
        ks = hits.map { |_, k, _| k }.compact.sort
        if ks.empty?
          # a line of the case outside its steps: the case itself, which is left out
          found << Finding.new(c, modes.first, label, nil, nil, hits.first[2].sub(/\A(?:spinel: )?\S+\.rb:\d+: /, ""), [], [], steps)
          rest_cases.delete(c)
          next
        end
        hits.each do |_, k, text|
          next unless k
          found << Finding.new(c, modes.first, label, k, steps[k].op, text.sub(/\A(?:spinel: )?\S+\.rb:\d+: /, ""), [], [],
                               steps[0..k])
        end
        rest = steps.each_index.reject { |k| ks.include?(k) }.map { |k| steps[k] }
        rest = steps[0...ks.first] unless OpSeqGen.valid?(c, rest)
        again[id] = rest
      end
      @pool.add { record(check(rest_cases, again)) }
      found
    end

    def reported_alone(c, steps, mode, stderr)
      label, detail = OpSeqProbe.gc_report(stderr)
      label && Finding.new(c, mode, label, nil, nil, detail, [], [], steps)
    end

    def record(found)
      @lock.synchronize { @findings.concat(found) }
    end

    # A finding's case with `steps` alone: whether it still differs in the
    # finding's way at the finding's operation.
    def still?(f, steps, holder = f.c.holder)
      c = f.c.dup
      c.holder = holder
      c.steps = steps
      return nil unless OpSeqGen.valid?(c, steps)
      yield if block_given?
      base = scratch("r")
      File.write(base + ".rb", OpSeqGen.program([c]))
      want = expected(base) or return nil
      bin, failure = build(base, f.mode)
      g = if bin
            got, ended, stderr = run(bin, f.mode, base)
            mine = got.key?(c.id) ? got[c.id] : { steps: {}, ended: false }
            judge(c, steps, f.mode, want[c.id], mine, ended, stderr) || reported_alone(c, steps, f.mode, stderr)
          else
            label, detail, at = failure
            lines = OpSeqProbe.read(base + ".rb").lines(chomp: true)
            k = at.filter_map { |n, _| OpSeqProbe.step_at(lines, n)&.last }.min
            Finding.new(c, f.mode, label, k, k && steps[k].op, detail, [], [], steps)
          end
      clean(base)
      g if g && g.label == f.label && g.op == f.op && OpSeqProbe.same_detail?(f, g)
    end

    # Takes operations out of a finding for as long as it stays the finding
    # (ddmin over its steps, the step that differs kept). Answers the
    # reduced finding and whether the budget ended it.
    def reduce(f, budget)
      left = budget
      best = f
      try = lambda do |steps, holder = best.c.holder|
        return nil if left <= 0
        # the budget counts builds: what the model does not accept costs none
        still?(f, steps, holder) { left -= 1 }
      end
      steps = f.where ? f.steps[0..f.where] : f.steps
      if steps.size < f.steps.size && (g = try.call(steps))
        best = g
      end
      steps = best.steps
      n = 2
      while steps.size >= 2 && left.positive?
        size = (steps.size / n.to_f).ceil
        parts = steps.each_slice(size).to_a
        took = false
        parts.each_index do |i|
          cand = (parts[0...i] + parts[(i + 1)..]).flatten(1)
          next if cand.empty?
          g = try.call(cand)
          next unless g
          best = g
          steps = cand
          n = [n - 1, 2].max
          took = true
          break
        end
        next if took
        break if n >= steps.size
        n = [n * 2, steps.size].min
      end
      if best.c.holder != "local" && (g = try.call(best.steps, "local"))
        best = g
      end
      [best, left <= 0]
    end
  end

  # A run's output with each sanitizer report in it as one line: `SANITIZER
  # <kind> in <the first frame's function>` for a memory error, `SANITIZER
  # <message> at <file:line>` for undefined behaviour. The runtime reads the
  # byte before a String's bytes for its tag, also of a C literal handed over
  # without one (tools/rt_san_check.sh counts those apart): such a report is
  # left out.
  SANITIZER = "!! sanitizer: ".freeze
  def self.reports(text)
    out = []
    block = nil
    shadow = false
    text.each_line(chomp: true) do |l|
      if shadow
        # the dump of the shadow memory and its legend follow a report
        next if l.match?(/\AShadow byte|\A(?:=>|\s+)0x\h+:|\A\s+[A-Z][\w ()-]*:\s+[\w\[\] ]*\z|\A==\d+==ABORTING/)
        shadow = false
      end
      if block
        block << l
        next unless l.start_with?("SUMMARY: AddressSanitizer") || l.match?(/\A==\d+==ABORTING/)
        kind = block.join("\n")[/ERROR: AddressSanitizer: (\S+)/, 1].to_s
        tag = kind == "global-buffer-overflow" && block.any? { |b| b.include?("is located 1 bytes before global variable") }
        fn = block.filter_map { |b| b[/\A\s*#\d+ 0x\h+ in (\S+)/, 1] }.find { |f| !f.start_with?("__interceptor", "__asan", "__sanitizer") }
        out << "#{SANITIZER}#{kind} in #{fn || 'no frame'}" unless tag
        block = nil
        shadow = true
      elsif l.match?(/\A=+\z/) && l.size > 20
        block = [l]
      elsif (m = l.match(/([^\s:]+:\d+):\d+: runtime error: (.*)/))
        out << "#{SANITIZER}#{m[2].gsub(/0x\h+/, 'ADDR')} at #{File.basename(m[1])}"
      elsif l.match?(/\A\s+#\d+ 0x\h+ /) || l.match?(/\ASUMMARY: UndefinedBehaviorSanitizer/)
        next
      else
        out << l
      end
    end
    out.concat(block) if block
    out.join("\n") + "\n"
  end

  # A file's text as UTF-8, whatever bytes a run wrote.
  def self.read(path) = File.read(path, mode: "rb").force_encoding("UTF-8").scrub("?")

  # A run with the variables of its mode and none of the collector's that
  # the caller exports: a plain run is plain also under SPINEL_GC_STRESS=2.
  def self.run_env(env, argv, timeout, out, err)
    clear = ProbeCommon::MODE_VARS.to_h { |v| [v, nil] }
    ProbeCommon.run_timed(argv, timeout, out, err, env: clear.merge(env))
  end

  # The case and step line `n` of a program is in: [id, k], k nil for a line
  # of the case outside its steps; nil for a line of no case.
  def self.step_at(lines, n)
    id = nil
    k = nil
    lines[0, n].each do |l|
      if (m = l.match(/\A\s*puts "#(\d+)\.(\d+)"\z/))
        id = m[1].to_i
        k = m[2].to_i
      elsif (m = l.match(/\A(?:def opseq_|class OpSeq)(\d+)\b/)) || (m = l.match(/\Aputs "#(\d+)"\z/))
        id = m[1].to_i
        k = nil
      end
    end
    id && [id, k]
  end

  # The collector's own report in a run's stderr: [label, detail] or nil.
  GC_LABELS = %w[gc-root gc-barrier].freeze
  def self.gc_report(stderr)
    if stderr.include?("SPINEL_GC_STRESS: the mark reached a freed slot")
      return ["gc-root", stderr[/the mark reached a freed slot.*\n(?:.*\n){0,3}/].to_s.strip]
    end
    return ["gc-root", stderr[/SPINEL_GC_VERIFY: .*/].to_s.sub(/ \*\*\*\z/, "")] if stderr.include?("*** SPINEL_GC_VERIFY: ")
    m = stderr[/GC (?:generational|frozen generation) check.*/]
    m && ["gc-barrier", m]
  end

  # How the lines `g` of a step differ from ruby's `w`: [label, detail].
  def self.difference(w, g, ended, stderr)
    gc = gc_report(stderr)
    return gc if gc
    report = g&.find { |l| l.start_with?(SANITIZER) }
    return ["sanitizer", report.delete_prefix(SANITIZER)] if report
    return ["timeout", "no answer in time"] if ended == "timeout"
    # an exception nothing rescues ends the program with its class in the last line
    uncaught = ended&.start_with?("exit") && stderr.lines.last.to_s[/\((\w+(?:::\w+)*)\)\s*\z/, 1]
    return ["wrong-exception", "#{uncaught} for none"] if uncaught
    return ["crash", ended + (stderr.empty? ? "" : ": " + stderr.lines.last.to_s.strip)] if ended
    raised = ->(ls) { ls&.filter_map { |l| l[/\A(?:#\d+ )?! (\S+)\z/, 1] }&.first }
    wr = raised.call(w)
    gr = raised.call(g)
    return ["wrong-exception", "#{gr || 'none'} for #{wr || 'none'}"] if wr != gr
    return ["output-diff", "no line"] if g.nil?
    i = (0...[w.size, g.size].max).find { |j| w[j] != g[j] }
    # the lines of a step: its value (when it prints one), then a and b
    part = if w.size == 3 || g.size == 3 then %w[value a b][i] || "extra"
           else %w[a b][i] || "extra"
           end
    ["output-diff", part]
  end

  def self.same_detail?(f, g)
    case f.label
    when "wrong-exception", "output-diff" then f.detail == g.detail
    when "crash" then f.detail[/\ASIG\w+|\Aexit \d+/] == g.detail[/\ASIG\w+|\Aexit \d+/]
    when "sanitizer" then f.detail == g.detail
    when "compile-error", "link-error", "compiler-failure" then f.detail.gsub(/\d+/, "N")[0, 60] == g.detail.gsub(/\d+/, "N")[0, 60]
    else true
    end
  end

  def self.source(f, reduced, capped)
    c = f.c.dup
    c.steps = f.steps
    head = ["# #{NAME}: #{f.label} (#{f.detail}) in mode #{f.mode}",
            "# case #{f.c.name}, #{f.steps.size} operations#{reduced ? ', reduced' : ''}#{capped ? ' (the budget ended the reduction)' : ''}",
            "# operation: #{f.op || '(none named)'}#{f.where ? " (step #{f.where})" : ''}"]
    unless f.want.empty? && f.got.empty?
      head << "# ruby:"
      head.concat(f.want.map { |l| "#   #{l[0, 400]}" })
      head << "# spinel:"
      head.concat(f.got.map { |l| "#   #{l[0, 400]}" })
    end
    head.join("\n") + "\n" + OpSeqGen.program([c])
  end

  def self.usage
    warn "usage: ruby tools/opseq_probe.rb [--kinds K,..] [--seed S] [--cases N] [--ops N] [--holders H,..] " \
         "[--modes M,..] [--batch B] [--jobs J] [--reduce R] [--budget BUILDS] [--timeout SEC] [--out DIR] [--keep] [--list]"
    4
  end

  def self.san_env
    need = %w[RT_SAN_CC RT_SAN_CFLAGS RT_SAN_LIB]
    missing = need.reject { |k| ENV[k] }
    raise OpSeqGen::GeneratorError, "mode asan needs #{missing.join(', ')}: run it as `make opseq-probe-san`" unless missing.empty?
    # the archives' paths are the Makefile's, from the repository's root
    root = File.expand_path("..", __dir__)
    { cc: ENV["RT_SAN_CC"].split, cflags: ENV["RT_SAN_CFLAGS"].split, lib: File.expand_path(ENV["RT_SAN_LIB"], root),
      objs: ENV.fetch("RT_SAN_PKG_OBJS", "").split.map { |o| File.expand_path(o, root) },
      ldflags: ENV.fetch("RT_SAN_LDFLAGS", "").split, root: root }
  end

  def self.main(argv)
    OpSeqGen.load_kinds
    # ruby and the programs read and print UTF-8 whatever the caller's locale
    ENV["LANG"] = "C.UTF-8"
    ENV.delete("LC_ALL")
    ENV.delete("LC_CTYPE")
    Encoding.default_external = Encoding::UTF_8
    root = File.expand_path("..", __dir__)
    opt = { kinds: nil, seed: 1, cases: 20, ops: 60, holders: OpSeqGen::HOLDERS, modes: %w[plain gcstress], batch: 10,
            jobs: 2, reduce: 1, budget: 60, timeout: 20, out: File.join(root, "build", "opseq-probe"), keep: false }
    until argv.empty?
      case (a = argv.shift)
      when "--list"
        OpSeqGen::KINDS.each_value { |k| puts "#{k.name} (#{k.family}): #{k.ops.size} operations" }
        return 0
      when "--kinds" then opt[:kinds] = argv.shift.to_s.split(",")
      when "--holders" then opt[:holders] = argv.shift.to_s.split(",")
      when "--modes" then opt[:modes] = argv.shift.to_s.split(",")
      when "--out" then opt[:out] = File.expand_path(argv.shift.to_s)
      when "--keep" then opt[:keep] = true
      when "--seed", "--cases", "--ops", "--batch", "--jobs", "-j", "--reduce", "--budget", "--timeout"
        opt[a.delete("-").then { |n| n == "j" ? :jobs : n.to_sym }] = Integer(argv.shift.to_s)
      else return usage
      end
    end
    %i[cases ops batch jobs timeout].each do |k|
      raise OpSeqGen::GeneratorError, "--#{k} #{opt[k]}: not a count of 1 or more" unless opt[k].positive?
    end
    %i[reduce budget].each { |k| raise OpSeqGen::GeneratorError, "--#{k} #{opt[k]}: negative" if opt[k].negative? }
    %i[kinds modes holders].each do |k|
      raise OpSeqGen::GeneratorError, "--#{k} names none" if opt[k] && opt[k].empty?
    end
    kinds = OpSeqGen::KINDS.values
    if opt[:kinds]
      kinds = opt[:kinds].flat_map do |n|
        got = kinds.select { |k| k.name == n || k.family == n }
        raise OpSeqGen::GeneratorError, "no kind #{n} (--list names them)" if got.empty?
        got
      end.uniq
    end
    (opt[:modes] - MODES.keys).each { |m| raise OpSeqGen::GeneratorError, "no mode #{m} (#{MODES.keys.join(', ')})" }
    (opt[:holders] - OpSeqGen::HOLDERS).each { |h| raise OpSeqGen::GeneratorError, "no holder #{h}" }
    spinel = File.expand_path(ENV["SPINEL"] || File.join(root, "bin", "spinel"))
    raise OpSeqGen::GeneratorError, "no compiler at #{spinel} (make, or SPINEL=)" unless File.executable?(spinel)
    ruby = ENV["RUBY"] || RbConfig.ruby
    san = opt[:modes].include?("asan") ? san_env : nil
    out = opt[:out]
    raise OpSeqGen::GeneratorError, "#{out} is not a directory" if File.exist?(out) && !File.directory?(out)
    if File.directory?(out) && !(Dir.children(out) - %w[summary.txt work] - (WRONG + REFUSED)).empty?
      raise OpSeqGen::GeneratorError, "#{out} holds other files"
    end
    FileUtils.rm_rf(out)
    work = File.join(out, "work")
    FileUtils.mkdir_p(work)
    # spinel keeps the C of a program that does not build in TMPDIR: it goes with the work
    ENV["TMPDIR"] = work
    started = Process.clock_gettime(Process::CLOCK_MONOTONIC)

    cases = []
    kinds.each do |kind|
      opt[:cases].times do |i|
        holder = opt[:holders][(opt[:seed] + i) % opt[:holders].size]
        cases << OpSeqGen.generate(kind, opt[:seed] + i, opt[:ops], holder: holder, id: cases.size + 1)
      end
    end
    probe = Probe.new(spinel, ruby, work, opt[:timeout], opt[:keep], opt[:modes], san)
    probe.pool = Pool.new(opt[:jobs], "programs")
    cases.each_slice(opt[:batch]) { |b| probe.pool.add { probe.record(probe.check(b)) } }
    probe.pool.run
    steps = cases.sum { |c| c.steps.size }

    # one finding a case and label: the first step
    findings = probe.findings.group_by { |f| [f.c.id, f.label] }.values.map { |fs| fs.min_by { |f| f.where || -1 } }
    families = findings.group_by(&:family)
    reduced = {}
    pool = Pool.new(opt[:jobs], "reductions")
    lock = Mutex.new
    families.each_value do |fs|
      next if fs.first.tier == "refused"
      fs.min_by(opt[:reduce]) { |f| f.steps.size }.each do |f|
        pool.add do
          r = probe.reduce(f, opt[:budget])
          lock.synchronize { reduced[f] = r }
        end
      end
    end
    pool.run

    lines = ["#{NAME}: seed #{opt[:seed]}, #{kinds.size} kinds, #{cases.size} cases, #{steps} operations, " \
             "modes #{opt[:modes].join(',')}, #{probe.ran[:builds]} builds, " \
             "#{(Process.clock_gettime(Process::CLOCK_MONOTONIC) - started).round}s",
             "spinel: #{spinel}", "ruby: #{`#{ruby} -v`.strip}", ""]
    by_tier = findings.group_by(&:tier)
    %w[wrong documented refused].each do |t|
      fs = by_tier.fetch(t, [])
      lines << "#{t}: #{fs.size} findings in #{fs.map(&:family).uniq.size} families" \
               "#{fs.empty? ? '' : ' (' + fs.map(&:label).tally.map { |l, n| "#{l} #{n}" }.join(', ') + ')'}"
    end
    lines << ""
    families.sort_by { |fam, fs| [%w[wrong documented refused].index(fs.first.tier), -fs.size, fam.join(" ")] }.each do |fam, fs|
      label, kind, op = fam
      f0 = fs.min_by { |f| f.steps.size }
      lines << "#{fs.first.tier} #{label} #{kind} `#{op.empty? ? '(no operation named)' : op}`: #{fs.size} cases " \
               "(#{fs.map(&:mode).tally.map { |m, n| "#{m} #{n}" }.join(', ')}; #{fs.map(&:detail).tally.max_by(&:last)[0][0, 120]})"
      shown = fs.select { |f| reduced.key?(f) }
      shown = [f0] if shown.empty?
      shown.each do |f|
        r, capped = reduced.fetch(f, [f, false])
        dir = File.join(out, label)
        FileUtils.mkdir_p(dir)
        path = File.join(dir, f.c.name + ".rb")
        File.write(path, source(r, reduced.key?(f), capped))
        File.write(File.join(dir, f.c.name + ".full.rb"), source(f, false, false)) if reduced.key?(f)
        lines << "    #{path.delete_prefix(root + '/')} (#{r.steps.size} operations#{capped ? ', budget ended' : ''})"
        next if r.want.empty? && r.got.empty?
        lines << "      ruby:   #{r.want.join(' | ')[0, 200]}"
        lines << "      spinel: #{r.got.join(' | ')[0, 200]}"
      end
      lines << "    others: #{(fs - shown).map { |f| f.c.name }.first(8).join(' ')}" if fs.size > shown.size
    end
    FileUtils.rm_rf(work) unless opt[:keep]
    File.write(File.join(out, "summary.txt"), lines.join("\n") + "\n")
    puts lines.first(8)
    puts "#{NAME}: #{File.join(out, 'summary.txt').delete_prefix(root + '/')}"
    by_tier.key?("wrong") ? 1 : 0
  rescue OpSeqGen::GeneratorError, ArgumentError, SystemCallError => e
    warn "#{NAME}: #{e.message}"
    4
  end
end

exit OpSeqProbe.main(ARGV) if $PROGRAM_NAME == __FILE__
