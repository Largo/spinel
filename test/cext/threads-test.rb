require 'tmpdir'
require 'fileutils'
require 'open3'
require 'rbconfig'
require_relative '../../tools/cext-record'
ROOT = File.expand_path('../..', __dir__)
def run(*args, env: {})
  out, err, status = Open3.capture3(env, *args)
  raise "#{args.join(' ')}\n#{out}#{err}" unless status.success?
  out
end
# A lock that stays held parks every worker, so this one has a deadline.
def run_within(seconds, *args, env: {}, status: 0)
  Open3.popen2e(env, *args) do |input, output, waiter|
    input.close
    reader = Thread.new { output.read }
    unless waiter.join(seconds)
      Process.kill('KILL', waiter.pid)
      raise "#{args.join(' ')}: still running after #{seconds} s"
    end
    raise "#{args.join(' ')}\n#{reader.value}" unless waiter.value.exitstatus == status
    reader.value
  end
end
PARKED = "[500, 500, 500, 500]\n10\n20\n"
EXITS = "[4200, 4200, 4200, 4200]\n"
WAITING = "42\n\"unrelated\"\n4\n[42, 42, 42, 42]\n"
ENDINGS = {'failure' => 1, 'failure_v' => 1, 'exit' => 3, 'nested' => 3}
Dir.mktmpdir('spinel-cxl-') do |tmp|
  CextRecord.record(name: 'cxl_sample', init: 'Init_cxl_sample',
    libs: [],
    sources: [File.join(ROOT, 'test/cext/threads/sample.c')],
    output: File.join(tmp, 'cxl_sample.json'), declarations: File.join(tmp, 'cxl_sample.rb'),
    object_archive: File.join(tmp, 'cxl_sample.a'))
  source = File.join(tmp, 'program.rb')
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/program.rb'), source)
  exe = File.join(tmp, 'program')
  run(File.join(ROOT, 'bin/spinel'), source, '--link', File.join(tmp, 'cxl_sample.a'), '-o', exe)
  [1, 2, 4].each do |workers|
    actual = run(exe, env: {'SPINEL_WORKERS' => workers.to_s})
    raise "unexpected output: #{actual}" unless actual == "80\n"
    stressed = run(exe, env: {'SPINEL_WORKERS' => workers.to_s, 'SPINEL_GC_STRESS' => '1', 'SPINEL_GC_VERIFY_GEN' => '1'})
    raise "GC stress changed output: #{stressed}" unless stressed == actual
  end
  source = File.join(tmp, 'interrupt.rb')
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/interrupt.rb'), source)
  interrupt_exe = File.join(tmp, 'interrupt')
  run(File.join(ROOT, 'bin/spinel'), source, '--link', File.join(tmp, 'cxl_sample.a'), '-o', interrupt_exe)
  [2, 4].each do |workers|
    actual = run(interrupt_exe, env: {'SPINEL_WORKERS' => workers.to_s})
    raise "unexpected interrupt output: #{actual}" unless actual == "kill ensured\ninterrupted\nraise ensured\n1\n"
  end
  source = File.join(tmp, 'parked.rb')
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/parked.rb'), source)
  parked_exe = File.join(tmp, 'parked')
  run(File.join(ROOT, 'bin/spinel'), source, '--link', File.join(tmp, 'cxl_sample.a'), '-o', parked_exe)
  [1, 2, 4].each do |workers|
    actual = run(parked_exe, env: {'SPINEL_WORKERS' => workers.to_s})
    raise "unexpected parked output: #{actual}" unless actual == PARKED
  end
  source = File.join(tmp, 'exits.rb')
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/exits.rb'), source)
  exits_exe = File.join(tmp, 'exits')
  run(File.join(ROOT, 'bin/spinel'), source, '--link', File.join(tmp, 'cxl_sample.a'), '-o', exits_exe)
  [1, 2, 4].each do |workers|
    actual = run_within(120, exits_exe, env: {'SPINEL_WORKERS' => workers.to_s})
    raise "unexpected exits output: #{actual}" unless actual == EXITS
  end
  source = File.join(tmp, 'waiting.rb')
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/waiting.rb'), source)
  waiting_exe = File.join(tmp, 'waiting')
  run(File.join(ROOT, 'bin/spinel'), source, '--link', File.join(tmp, 'cxl_sample.a'), '-o', waiting_exe)
  [1, 2, 4].each do |workers|
    actual = run_within(120, waiting_exe, env: {'SPINEL_WORKERS' => workers.to_s})
    raise "unexpected waiting output: #{actual}" unless actual == WAITING
  end
  source = File.join(tmp, 'finished.rb')
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/finished.rb'), source)
  finished_exe = File.join(tmp, 'finished')
  run(File.join(ROOT, 'bin/spinel'), source, '--link', File.join(tmp, 'cxl_sample.a'), '-o', finished_exe)
  [1, 4].each do |workers|
    actual = run_within(120, finished_exe, env: {'SPINEL_WORKERS' => workers.to_s})
    raise "unexpected finished output: #{actual}" unless actual == "released\n"
  end
  source = File.join(tmp, 'ending.rb')
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/ending.rb'), source)
  ending_exe = File.join(tmp, 'ending')
  run(File.join(ROOT, 'bin/spinel'), source, '--link', File.join(tmp, 'cxl_sample.a'), '-o', ending_exe)
  ENDINGS.each do |mode, status|
    actual = run_within(120, ending_exe, mode, env: {'SPINEL_WORKERS' => '4'}, status: status)
    raise "unexpected #{mode} ending: #{actual}" unless actual.lines.include?("other: 1\n")
  end
  native = File.join(tmp, 'native'); FileUtils.mkdir_p(native)
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/sample.c'), File.join(native, 'cxl_sample.c'))
  %w[program interrupt parked exits waiting finished ending].each do |name|
    FileUtils.cp(File.join(ROOT, "test/cext/threads/#{name}.rb"), File.join(native, "#{name}.rb"))
  end
  Dir.chdir(native) do
    run(RbConfig.ruby, '-rmkmf', '-e', 'create_makefile("cxl_sample")')
    run('make', env: CextRecord::MAKE_ENV)
    raise 'CRuby serialization differs' unless run(RbConfig.ruby, 'program.rb') == "80\n"
    raise 'CRuby interruption differs' unless run(RbConfig.ruby, 'interrupt.rb') == "kill ensured\ninterrupted\nraise ensured\n1\n"
    raise 'CRuby parked differs' unless run(RbConfig.ruby, 'parked.rb') == PARKED
    raise 'CRuby exits differs' unless run(RbConfig.ruby, 'exits.rb') == EXITS
    raise 'CRuby waiting differs' unless run(RbConfig.ruby, 'waiting.rb') == WAITING
    raise 'CRuby finished differs' unless run(RbConfig.ruby, 'finished.rb') == "released\n"
    ENDINGS.each do |mode, status|
      actual = run_within(120, RbConfig.ruby, 'ending.rb', mode, status: status)
      raise "CRuby #{mode} ending differs: #{actual}" unless actual.lines.include?("other: 1\n")
    end
  end
end
puts 'CXL threaded bridge: CRuby oracle and GC stress passed'
