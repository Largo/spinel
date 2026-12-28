# Read mkmf's flags; the host CRuby configures (tools/cext/extconf-spinel.rb),
# Spinel compiles the extension.
require 'fileutils'
require 'digest'
require 'open3'
require 'shellwords'
require 'tmpdir'
require 'json'

module CextExtconf
  class Refusal < StandardError; end
  module_function

  PRELOAD = 'tools/cext/extconf-spinel.rb'

  # What mkmf's tests compile and link with: Spinel's headers, and a library
  # with the names of the runtime's part of the API. (The runtime itself links
  # only into a program the compiler made.)
  def environment(dir, cc)
    runtime = CextRecord.runtime_symbols(false)
    functions = CextRecord.runtime_symbols(false, functions: true).grep(CextRecord::API_NAMES)
    source = File.join(dir, 'spinel-api.c')
    data = runtime.grep(CextRecord::API_NAMES) - functions
    File.write(source, functions.sort.map { |name| "void #{name}(void) {}\n" }.join + data.sort.map { |name| "void *#{name}[4];\n" }.join)
    object = File.join(dir, 'spinel-api.o')
    library = File.join(dir, 'libspinel-api.a')
    CextRecord.command(*Shellwords.split(cc), '-w', '-fno-builtin', '-c', source, '-o', object)
    CextRecord.command('ar', 'rcs', library, object)
    {'CC' => cc, 'CXX' => Shellwords.join(CextRecord.cxx_compiler(Shellwords.split(cc))), 'SPINEL_CEXT_INCLUDE' => File.join(CextRecord::ROOT, 'include'), 'SPINEL_CEXT_LIBRARY' => library,
     'SPINEL_CEXT_DEFINES' => CextRecord.ship_defines(runtime).join(' ')}
  end

  def configure(root, cache:, cc:)
    scripts = Dir.glob(File.join(root, 'ext/**/extconf.rb')).sort
    return [] if scripts.empty?
    ruby = ENV.fetch('SPIN_CEXT_RUBY', 'ruby')
    out, err, status = Open3.capture3(ruby, '-e', 'abort unless RUBY_ENGINE == "ruby"; print RUBY_DESCRIPTION, "\n", RbConfig.ruby')
    raise Refusal, 'C extension needs [cext.*] in spin.toml or a host CRuby (SPIN_CEXT_RUBY)' unless status.success?
    host = out.lines.last.to_s
    files = Dir.glob(File.join(root, '**/*'), File::FNM_DOTMATCH).select do |path|
      relative = path.delete_prefix(root + '/')
      File.file?(path) && !relative.split('/').any? { |part| %w[.git build .spin].include?(part) } && !path.start_with?(File.expand_path(cache) + '/')
    end.sort
    bytes = out.b + cc.b
    sdk = [PRELOAD, 'include/ruby.h', 'lib/sp_cext_api.c', 'lib/sp_cext_bridge.c'].map { |path| File.join(CextRecord::ROOT, path) }
    sdk.concat(Dir.glob(File.join(CextRecord::ROOT, 'include/ruby/*.h')).sort)
    sdk.each { |path| bytes << File.binread(path) << "\0" if File.file?(path) }
    files.each { |path| bytes << path.delete_prefix(root).b << "\0" << File.binread(path) << "\0" }
    key = Digest::SHA256.hexdigest(bytes)
    FileUtils.mkdir_p(cache)
    target = File.join(cache, 'extconf-' + key)
    File.open(target + '.lock', 'w') do |lock|
      lock.flock(File::LOCK_EX)
      makefiles = scripts.map { |script| File.join(target, File.dirname(script.delete_prefix(root + '/')), 'Makefile') }
      complete = File.file?(File.join(target, 'complete')) && makefiles.all? { |path| File.file?(path) }
      complete &&= File.read(File.join(target, 'complete')) == key
      if complete
        begin
          artifacts = JSON.parse(File.read(File.join(target, 'artifacts.json')))
          complete = artifacts.is_a?(Array) && artifacts.all? { |path| File.file?(File.join(target, path)) }
        rescue StandardError
          complete = false
        end
      end
      unless complete
        scratch = Dir.mktmpdir('extconf-', cache)
        api = Dir.mktmpdir('extconf-api-')
        begin
          env = environment(api, cc)
          files.each do |path|
            destination = File.join(scratch, path.delete_prefix(root + '/'))
            FileUtils.mkdir_p(File.dirname(destination))
            FileUtils.cp(path, destination)
          end
          scripts.each do |script|
            copied = File.join(scratch, script.delete_prefix(root + '/'))
            output, errors, configured = Open3.capture3(env, ruby, '-r', File.join(CextRecord::ROOT, PRELOAD), File.basename(copied), '--use-system-libraries', chdir: File.dirname(copied))
            raise Refusal, "extconf failed: #{output}#{errors}; provide [cext.*] in spin.toml" unless configured.success?
            generate(File.join(File.dirname(copied), 'Makefile'), host)
            recipe(File.join(File.dirname(copied), 'Makefile'))
          end
          # mkmf and extconf can embed absolute paths to generated vendor
          # archives. Preserve those references when publishing the cache.
          Dir.glob(File.join(scratch, '**/Makefile')).each do |makefile|
            File.write(makefile, File.read(makefile).gsub(scratch, target))
          end
          artifacts = Dir.glob(File.join(scratch, '**/*'), File::FNM_DOTMATCH)
            .select { |path| File.file?(path) }.map { |path| path.delete_prefix(scratch + '/') }.sort
          File.write(File.join(scratch, 'artifacts.json'), JSON.generate(artifacts))
          File.write(File.join(scratch, 'complete'), key)
          FileUtils.rm_rf(target) if File.exist?(target)
          File.rename(scratch, target)
        ensure
          FileUtils.rm_rf(api)
          FileUtils.rm_rf(scratch) if File.exist?(scratch)
        end
      end
    end
    scripts.map do |script|
      dir = File.dirname(script.delete_prefix(root + '/'))
      in_place(root, dir.delete_prefix('ext/'), recipe(File.join(target, dir, 'Makefile')))
    end
  rescue Errno::ENOENT => error
    raise Refusal, "C extension needs [cext.*] in spin.toml or a host CRuby: #{error.message}"
  end

  # make leaves the extension beside its Makefile too. A gem with ext/ among its require_paths loads it from there
  # (digest-crc's `require 'digest/crc32/crc32_ext'` of ext/digest/crc32): its Ruby names that path and not the
  # installed one.
  def in_place(root, dir, recipe)
    feature = recipe.fetch('require')
    path = dir + '/' + recipe.fetch('name')
    return recipe if path == feature
    code = Dir.glob(File.join(root, 'lib/**/*.rb')).sort.map { |file| File.binread(file) }
    names = ->(wanted) { code.any? { |text| text.include?("'" + wanted + "'") || text.include?('"' + wanted + '"') } }
    return recipe if names.call(feature) || !names.call(path)
    recipe.merge('require' => path)
  end

  def variables(path)
    values = {}
    # a newline after an odd run of backslashes continues the line, as make
    # reads it (LF, or CRLF where the Makefile was written on Windows); after
    # an even run the backslashes are escaped and the newline ends it
    File.read(path).gsub(/\\+\r?\n/) { |m| m.count('\\').odd? ? m.sub(/\\\r?\n\z/, ' ') : m }.each_line do |line|
      match = line.match(/\A\s*([A-Za-z_][A-Za-z_0-9]*)\s*(\+=|:=|\?=|=)\s*(.*?)\s*\z/)
      next unless match
      key, operation, value = match.captures
      if operation == '+='
        values[key] = values.fetch(key, '') + ' ' + value
      elsif operation != '?=' || !values.key?(key)
        values[key] = value
      end
    end
    values
  end

  def expand(value, values)
    30.times do
      changed = value.gsub(/\$\(([A-Za-z_][A-Za-z_0-9]*)\)|\$\{([A-Za-z_][A-Za-z_0-9]*)\}/) { values.fetch($1 || $2, '') }
      return changed unless changed.match?(/\$[({]/)
      raise Refusal, 'extconf Makefile contains recursive or computed flags; provide [cext.*] in spin.toml' if changed == value
      value = changed
    end
    raise Refusal, 'extconf Makefile flag expansion exceeds 30 levels'
  end

  # [the flags a source is compiled with, the libraries named among them]
  def compiler_flags(words, dir, ruby_dirs, spinel)
    flags = []
    cflag_libs = []
    index = 0
    while index < words.length
      word = words[index]
      if %w[-I -D -U].include?(word)
        index += 1
        raise Refusal, 'extconf compiler flag has no argument' unless words[index]
        word += words[index]
      end
      if word == '-arch'
        index += 1
        raise Refusal, 'extconf architecture flag has no argument' unless words[index]
      elsif word.start_with?('-I')
        path = File.expand_path(word[2..], dir)
        flags << '-I' + path unless ruby_dirs.any? { |ruby_dir| path == ruby_dir || path.start_with?(ruby_dir + '/') }
      elsif word == '-include'
        index += 1
        # mkmf's stdbool preinclude is redundant with the restricted ruby.h.
        raise Refusal, 'extconf preincluded headers require an explicit [cext.*] recipe' unless words[index] == 'stdbool.h'
      elsif spinel.include?(word)
        # (the recorder and the archive's compile give their own)
      elsif word.start_with?('-D', '-U', '-std=', '-O', '-W', '-g', '-f', '-m') || word == '-pipe' || word == '-pthread' || word == '-pedantic'
        flags << word
      elsif word.match?(/\A-l[A-Za-z0-9_.+-]+\z/)
        # mkmf links with CFLAGS too, so CRuby links a library named there (blurhash's `$CFLAGS += ' -lm'`).
        cflag_libs << word
      else
        raise Refusal, "unsupported extconf compiler flag #{word.inspect}; provide [cext.*] in spin.toml"
      end
      index += 1
    end
    [flags.uniq, cflag_libs]
  end

  # The files make compiles; one that is not there is named as the .c beside the extconf.
  def listed_sources(get, dir)
    srcdir = File.expand_path(get.call('srcdir'), dir)
    # Not SRCS when OBJS is set: SRCS also holds every .c in the directory ($objs leaves bcrypt's crypt.c out) and names
    # x86.c for an x86.o that make builds from x86.S, while OBJS is what make links.
    objects = Shellwords.split(get.call('OBJS'))
    if objects.empty?
      Shellwords.split(get.call('SRCS')).map { |file| File.expand_path(file, srcdir) }
    else
      # where make looks for each object's source: beside the extconf, on VPATH ($VPATH, for sources in
      # subdirectories that $srcs lists), and in the build directory
      places = [srcdir, *get.call('VPATH').split(/[:\s]+/).map { |place| File.expand_path(place, dir) }, dir].uniq
      objects.map do |object|
        stem = object.delete_suffix('.o')
        found = nil
        ['.c', *CextRecord::CXX, *CextRecord::ASSEMBLY].each do |ext|
          found ||= places.map { |place| File.expand_path(stem + ext, place) }.find { |candidate| File.file?(candidate) }
        end
        found || File.expand_path(stem + '.c', srcdir)
      end
    end
  end

  # Sources that make writes ahead of compiling them (numo-narray's t_int8.c, by the rules its extconf put into
  # depend): one that is not there and that the Makefile has a rule for. The rule may run `ruby`, the one configuring.
  def generate(makefile, ruby)
    values = variables(makefile)
    dir = File.dirname(makefile)
    get = ->(key) { expand(values.fetch(key, ''), values) }
    missing = listed_sources(get, dir).reject { |path| File.file?(path) }.map { |path| File.basename(path) }
    return if missing.empty?
    made = File.read(makefile).scan(/^([^\s#:=][^#:=]*):(?!=)/).flat_map { |targets| targets[0].split }
    wanted = missing & made
    return if wanted.empty?
    path = [File.dirname(ruby), ENV.fetch('PATH', '')].join(File::PATH_SEPARATOR)
    output, errors, status = Open3.capture3(CextRecord::MAKE_ENV.merge('PATH' => path), 'make', *wanted, chdir: dir)
    raise Refusal, "make #{wanted.join(' ')} failed: #{output}#{errors}; provide [cext.*] in spin.toml" unless status.success?
  end

  def recipe(makefile)
    values = variables(makefile)
    dir = File.dirname(makefile)
    get = ->(key) { expand(values.fetch(key, ''), values) }
    name = get.call('TARGET')
    raise Refusal, 'extconf did not generate a C extension target' unless name.match?(/\A[A-Za-z_][A-Za-z_0-9]*\z/)
    sources = listed_sources(get, dir).uniq
    raise Refusal, 'extconf did not name its C sources' if sources.empty? || sources.any? { |path| !CextRecord.source?(path) }
    spinel = CextRecord.ship_defines(CextRecord.runtime_symbols(false))
    ruby_dirs = %w[hdrdir rubyhdrdir arch_hdrdir rubyarchhdrdir].map { |key| File.expand_path(get.call(key), dir) }.uniq
    flags, cflag_libs = compiler_flags(Shellwords.split(%w[INCFLAGS CPPFLAGS CFLAGS].map { |key| get.call(key) }.join(' ')), dir, ruby_dirs, spinel)
    cxxflags = nil
    if sources.any? { |path| CextRecord.cxx?(path) }
      cxxflags, more = compiler_flags(Shellwords.split(%w[INCFLAGS CPPFLAGS CXXFLAGS].map { |key| get.call(key) }.join(' ')), dir, ruby_dirs, spinel)
      cflag_libs |= more
    end
    link_words = Shellwords.split(%w[LOCAL_LIBS LIBS DLDFLAGS].map { |key| get.call(key) }.join(' '))
    # Not the host CRuby's own library, which mkmf's LIBS names for a shared-libruby Ruby: the extension links into a Spinel program.
    libruby = ['-l' + get.call('RUBY_SO_NAME'), get.call('LIBRUBY'), get.call('LIBRUBY_A')].reject { |word| word.empty? || word == '-l' }
    libs = cflag_libs.dup
    index = 0
    while index < link_words.length
      word = link_words[index]
      if word == '-L' || word == '-l'
        index += 1
        raise Refusal, 'extconf library flag has no argument' unless link_words[index]
        word += link_words[index]
      end
      libs << word if word.start_with?('-l', '-L') || word.end_with?('.a', '.so', '.dylib')
      index += 1
    end
    libs = libs.reject { |word| libruby.include?(word) }
    libs = libs.map { |word| word.start_with?('-L') ? '-L' + File.expand_path(word[2..], dir) : word.start_with?('-l') ? word : File.expand_path(word, dir) }
    libs = libs.uniq
    # A static archive takes what it needs from the libraries after it. mkmf names some ahead of it as well
    # (hiredis-client's -lssl, and the libhiredis.a its libhiredis_ssl.a calls), which CRuby's own link flags keep and
    # the linker's default drops; a shared object may also leave a function undefined that a program may not.
    last = libs.rindex { |word| word.end_with?('.a') }
    libs += libs.first(last).reject { |word| word.start_with?('-') }.concat(libs.first(last).select { |word| word.start_with?('-l') }) if last
    prefix = get.call('target_prefix').sub(/\A\//, '')
    feature = prefix.empty? ? name : prefix + '/' + name
    recipe = {'name' => name, 'init' => 'Init_' + name, 'sources' => sources, 'cflags' => flags, 'libs' => CextRecord.link_libs(sources, libs), 'require' => feature}
    recipe['cxxflags'] = cxxflags if cxxflags
    recipe
  end
end
