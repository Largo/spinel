#!/usr/bin/env ruby
# Build-time tool only. No extension is executed by an ordinary spin build.
require "digest"
require "json"
require "open3"
require "tmpdir"
require "shellwords"

module CextRecord
  class Refusal < StandardError; end
  def self.sdk_root
    program = File.expand_path($PROGRAM_NAME)
    program = File.realpath(program) if File.file?(program)
    dir = File.dirname(program)
    candidates = [dir, File.dirname(dir), File.expand_path("..", __dir__)]
    candidates.each do |candidate|
      return candidate if File.file?(File.join(candidate, "include/ruby.h")) && File.file?(File.join(candidate, "tools/cext/recorder.c"))
    end
    File.expand_path("..", __dir__)
  end
  ROOT = sdk_root
  # The environment of a `make` run on an mkmf Makefile. A gmake parent's
  # MAKEFLAGS (its jobserver option) is an error to BSD make, the `make` of
  # the BSDs.
  MAKE_ENV = {"MAKEFLAGS" => nil, "MFLAGS" => nil, "MAKELEVEL" => nil}.freeze
  # Only deterministic libc helpers are allowed in this initial subset. In
  # particular getenv/environ, files, clocks, dynamic loading and process APIs
  # cannot be reached even through a local helper in Init. The names from
  # bcmp on are the ones an optimizing compiler puts in place of the others
  # (clang's bcmp for a memcmp tested against zero, gcc's stpcpy for a strcpy
  # whose end is used, Darwin's bzero and memset_pattern for a fill loop); one
  # only some C libraries have is a library's own elsewhere (`libs:`).
  # What an Init asks of its own process (geteuid and the like) is a number it
  # keeps: the program asks again, and refuses definitions other than these.
  LIBC = [*%w[malloc calloc realloc free memcpy memmove memset memcmp strlen
            strcmp strncmp strcpy strncpy strcat strchr strrchr strstr
            __stack_chk_fail __stack_chk_guard __memcpy_chk __memmove_chk
            __memset_chk __strcpy_chk __strncpy_chk __strcat_chk
            __chkstk_darwin
            pthread_mutex_init pthread_mutex_lock pthread_mutex_unlock pthread_mutex_destroy
            bcmp bzero stpcpy __stpcpy_chk
            snprintf __snprintf_chk
            getuid geteuid getgid getegid getpagesize sysconf umask],
          # (FD_SET and FD_ISSET of Darwin's headers ask it whether the number fits the set)
          *(%w[__bzero memset_pattern4 memset_pattern8 memset_pattern16 __darwin_check_fd_set_overflow] if RUBY_PLATFORM.include?("darwin")),
          *(%w[__memcmpeq mempcpy __mempcpy_chk] if RUBY_PLATFORM.include?("linux"))].freeze
  # Data an Init may name: the C library's own, which decides nothing it
  # declares. environ is replaced by an empty one while Init runs.
  LIBC_DATA = %w[stdin stdout stderr __stdinp __stdoutp __stderrp __cpu_model in6addr_any in6addr_loopback environ __environ].freeze
  # A library's functions that Init may run: they answer which version the
  # library is and change nothing (OpenSSL_version, zlibVersion, sqlite3_libversion).
  LIBRARY_VERSION = /(?:\A|_|[a-z])[vV]ersion(?:_(?:num|number|text|string|str|major|minor|patch))?\z/
  # ...or start it, which only this process sees (curl_global_init, redisInitOpenSSL).
  LIBRARY_INIT = /(?:\A|_|[a-z])(?:init|Init|initialize|Initialize)(?:_|[A-Z]|\z)/
  # The C library's functions that Init may run: they answer from their arguments alone.
  LIBC_INIT = %w[snprintf __snprintf_chk gmtime_r].freeze
  # What the recorder answers for Init instead of the C library: a clock that stands still, and what the machine is. A
  # constant made after such a question is declared without its value (recorder.c).
  LIBC_ANSWERED = %w[time clock_gettime gettimeofday sysconf getpagesize].freeze
  OUTLINE_ATOMICS = /\A__aarch64_(?:cas|swp|ld(?:add|clr|eor|set))(?:1|2|4|8|16)_(?:relax|acq|rel|acq_rel|sync)\z/
  # A C source is compiled twice. The recorder's object runs Init at build
  # time and is thrown away; the object that is archived for the program is
  # compiled for the runtime, where the accessors CRuby inlines are inline
  # too (SP_CEXT_INLINE, include/ruby/spinel_direct.h). Both see the
  # recorder's define: a source that tests it registers the same methods in
  # the same order in both, which is what binds a method to its function.
  RECORD_DEFINES = ["-DSP_CEXT_RECORDER"].freeze
  # CRuby's own headers make an extension use GNU C (strncasecmp, M_PI). Not
  # the compiler's default: in C23 `VALUE (*)()` takes no arguments. A -std of
  # the extension's own comes later and wins.
  C_STD = "-std=gnu17"
  # The runtime names the layout its inline accessors read by this symbol.
  DIRECT_ABI = /\Asp_cext_direct_abi_[0-9]+\z/
  # What the inline accessors read of the runtime besides the API's functions.
  INLINE_IMPORTS = %w[sp_cext_data_classes sp_cext_immediate_class].freeze
  # Match C tokens after preprocessing, not source-text strings/comments.
  # (1'000 is one number of C++)
  TOKEN = /"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|[A-Za-z_][A-Za-z_0-9]*|(?:0[xX][0-9a-fA-F]+|[0-9]+)(?:'[0-9a-fA-F]+)*[uUlL]*|[^\s]/m
  module_function

  def command(*args)
    out, err, status = Open3.capture3(*args)
    raise Refusal, "#{File.basename(args[0])}: #{err.strip}" unless status.success?
    out
  end

  # Compilers to run at once, for an extension of many sources.
  JOBS = ENV.fetch("SPIN_CEXT_JOBS", "4").to_i.clamp(1, 64)

  # Several commands, JOBS at a time, their output thrown away; each with its error output in a file of dir.
  def commands(list, dir)
    running = []
    list.each_with_index do |args, i|
      finish(running) if running.size >= JOBS
      errors = File.join(dir, "command#{i}.err")
      running << [Process.spawn(*args, out: File::NULL, err: errors), args[0], errors]
    end
    finish(running) until running.empty?
  ensure
    running.each { |pid, _, _| Process.waitpid2(pid) }
  end

  def finish(running)
    pid, program, errors = running.shift
    status = Process.waitpid2(pid)[1]
    raise Refusal, "#{File.basename(program)}: #{File.read(errors).strip}" unless status.success?
  end

  def c_string(tokens, api = "rb_intern")
    raise Refusal, "#{api}: method IDs must be literal C strings" unless !tokens.empty? && tokens.all? { |t| t.start_with?('"') }
    value = tokens.map do |t|
      t[1...-1].gsub(/\\(?:[0-7]{1,3}|x[0-9a-fA-F]+|.)/m) do |e|
        case e[1]
        when "0".."7" then e[1..].to_i(8).chr(Encoding::BINARY)
        when "x" then e[2..].to_i(16).chr(Encoding::BINARY)
        when '"', "\\", "?", "'" then e[1]
        when "n" then "\n"
        when "r" then "\r"
        when "t" then "\t"
        else raise Refusal, "#{api}: unsupported C string escape #{e}"
        end
      end
    end.join
    raise Refusal, "#{api}: only printable ASCII IDs are supported" unless value.bytes.all? { |b| (b >= 32 && b < 127) || (api == "rb_eval_string" && [9, 10, 13].include?(b)) }
    value
  rescue RangeError
    raise Refusal, "#{api}: C string escape is out of byte range"
  end

  def source_only(text)
    selected = true; headers = {}; own = []
    text.each_line do |line|
      if line.start_with?("#") && line =~ /^#\s+\d+\s+"([^"]+)"(.*)/
        file, flags = $1, $2
        headers[file] = File.expand_path(file).start_with?(File.join(ROOT, "include") + "/") unless headers.key?(file)
        selected = !flags.split.include?("3") && !headers[file]
      elsif selected && !line.match?(/^#(define|undef)\s/)   # (-g3 keeps them: `#undef rb_intern` calls nothing)
        own << line
      end
    end
    own.join
  end

  def arguments(tokens, start)
    args = [[]]; depth = 0; i = start
    while i < tokens.length
      t = tokens[i]
      return [args, i] if t == ")" && depth == 0
      if t == "," && depth == 0
        args << []
      else
        depth += 1 if ["(", "[", "{"].include?(t)
        depth -= 1 if [")", "]", "}"].include?(t)
        args[-1] << t
      end
      i += 1
    end
    raise Refusal, "scanner: unterminated API call"
  end

  # What the C of an extension can hand back to Ruby (the manifest's "host"):
  # what it was handed, what it makes, what it looks up. The host is closed
  # (a value from the C is one of those) only where every function of Ruby's
  # C API the extension calls is on HOST_CLOSED_API: one that makes a builtin
  # value or an instance of a class the extension defines or was handed,
  # reads an argument or a container, defines, raises, or calls a method by
  # a literal name. A function on HOST_OPEN_API, or on neither list (a new
  # function of the API errs on the slow side), opens it: a value from the
  # C may then be anything. tools/cext-host-api-check.rb lists the
  # functions the headers declare that are on neither list.
  #
  # Two sources need no rule of their own. A function pointer the extension
  # hands to the API (a method, an rb_block_call or rb_ensure callback) is
  # its own C, whose calls of the API are among the symbols read here. A
  # library linked without its source cannot call the API: the import probe
  # links the extension's objects with the libraries alone, so a Ruby symbol
  # such a library referenced would be undefined there; what it makes
  # reaches Ruby only through the extension's own calls, which are on the
  # lists.
  HOST_CLOSED_API = %w[
    rb_absint_size rb_apply rb_ary_delete rb_ary_entry rb_ary_new rb_ary_new_capa rb_ary_new_from_args
    rb_ary_new_from_values rb_ary_pop rb_ary_push rb_ary_store rb_ary_subseq rb_ascii8bit_encindex
    rb_ascii8bit_encoding rb_big2ll rb_big2ull rb_block_call rb_block_given_p rb_block_proc rb_bug rb_check_type
    rb_check_typeddata rb_class2name rb_class_inherited_p rb_class_new_instance_kw rb_const_defined
    rb_data_typed_object_wrap rb_data_typed_object_zalloc rb_default_internal_encoding rb_define_alias
    rb_define_alloc_func rb_define_attr rb_define_class rb_define_class_under rb_define_const rb_define_method
    rb_define_module rb_define_module_function rb_define_module_under rb_define_private_method
    rb_define_singleton_method rb_enc_associate rb_enc_associate_index rb_enc_codepoint_len rb_enc_find_index
    rb_enc_from_encoding rb_enc_from_index rb_enc_get rb_enc_get_index rb_enc_interned_str rb_enc_interned_str_cstr
    rb_enc_mbmaxlen rb_enc_name rb_enc_str_coderange rb_enc_str_new rb_enc_to_index rb_ensure rb_error_arity
    rb_exc_new rb_exc_new_cstr rb_exc_raise rb_extend_object rb_ext_ractor_safe rb_fatal rb_fd_init rb_fd_isset
    rb_fd_set rb_fd_term rb_float_new rb_funcall rb_funcallv rb_gc_location rb_gc_mark rb_gc_mark_locations
    rb_gc_mark_movable rb_gc_register_address rb_gc_register_mark_object rb_gc_start rb_gc_unregister_address
    rb_global_variable rb_hash_aref rb_hash_aset rb_hash_clear rb_hash_dup rb_hash_foreach rb_hash_freeze
    rb_hash_lookup rb_hash_lookup2 rb_hash_new rb_hash_new_capa rb_id2name rb_include_module rb_integer_pack
    rb_intern rb_intern2 rb_isspace rb_iter_break rb_iter_break_value rb_ivar_defined rb_ivar_get rb_ivar_set
    rb_iv_get rb_iv_set rb_jump_tag rb_ll2inum rb_num2chr rb_num2dbl rb_num2int rb_num2ll rb_num2long
    rb_num2short rb_num2uint rb_num2ull rb_num2ulong rb_num2ushort rb_obj_alloc rb_obj_classname rb_obj_freeze
    rb_obj_frozen_p rb_obj_is_kind_of rb_proc_arity rb_protect rb_raise rb_scan_args rb_set_errinfo rb_sprintf
    rb_str_buf_new rb_str_cat rb_str_cat_cstr rb_str_dup rb_str_encode rb_str_export_to_enc rb_str_freeze
    rb_str_intern rb_str_modify rb_str_modify_expand rb_str_new rb_str_new_cstr rb_str_new_frozen rb_str_plus
    rb_str_replace rb_str_resize rb_str_set_len rb_str_substr rb_struct_define rb_struct_new rb_sym2str rb_sys_fail
    rb_thread_call_without_gvl rb_thread_fd_select rb_type rb_ull2inum rb_undef_alloc_func rb_undef_method
    rb_usascii_encindex rb_usascii_encoding rb_utf8_encindex rb_utf8_encoding rb_utf8_str_new rb_utf8_str_new_cstr
    rb_warn rb_warning rb_yield rb_yield_values rb_yield_values2 ruby_strdup ruby_xcalloc ruby_xfree ruby_xmalloc
    ruby_xmalloc2 ruby_xrealloc ruby_xrealloc2 sp_cext_allocv sp_cext_array_len sp_cext_check_convert
    sp_cext_data_ptr sp_cext_data_type sp_cext_enc_coderange sp_cext_fix2long sp_cext_flonum_p sp_cext_hash_size
    sp_cext_int2fix sp_cext_integer_sign sp_cext_no_layout sp_cext_obj_as_string sp_cext_obj_write
    sp_cext_obj_written sp_cext_special_const_p sp_cext_string_cstr sp_cext_string_len sp_cext_string_ptr
    sp_cext_struct_get sp_cext_to_str sp_st_murmur_finish sp_st_murmur_step
    rb_absint_numwords rb_alloc_tmp_buffer rb_alloc_tmp_buffer_with_count rb_any_to_s rb_ary_aref rb_ary_cat
    rb_ary_clear rb_ary_concat rb_ary_delete_at rb_ary_dup rb_ary_each rb_ary_freeze rb_ary_includes
    rb_ary_join rb_ary_plus rb_ary_replace rb_ary_resize rb_ary_reverse rb_ary_shift rb_ary_sort
    rb_ary_sort_bang rb_ary_to_s rb_ary_unshift rb_assoc_new rb_big2dbl rb_big2str rb_big_cmp rb_big_norm
    rb_category_warn rb_check_arity rb_check_frozen rb_class_name rb_class_path rb_cloexec_dup rb_cloexec_dup2
    rb_cloexec_fcntl_dupfd rb_cloexec_open rb_cloexec_pipe rb_cmpint rb_cstr2inum rb_cstr_to_dbl
    rb_cstr_to_inum rb_data_object_wrap rb_data_object_zalloc rb_dbl2big rb_default_external_encoding
    rb_define_protected_method rb_during_gc rb_enc_check rb_enc_compatible rb_enc_copy rb_enc_default_external
    rb_enc_default_internal rb_enc_find rb_enc_mbcput rb_enc_mbminlen rb_enc_raise rb_enc_sprintf
    rb_enc_str_asciicompat_p rb_enc_str_asciionly_p rb_enc_str_buf_cat rb_enc_str_new_cstr rb_enc_strlen
    rb_enc_symname_p rb_eof_error rb_error_frozen rb_error_frozen_object rb_exc_new_str rb_external_str_new
    rb_external_str_new_cstr rb_external_str_new_with_enc rb_extract_keywords rb_f_notimplement rb_fd_clr
    rb_fd_copy rb_fd_dup rb_fd_fix_cloexec rb_fd_max rb_fd_ptr rb_fd_select rb_fd_zero rb_filesystem_encoding
    rb_filesystem_str_new rb_filesystem_str_new_cstr rb_float_value rb_free_tmp_buffer rb_gc
    rb_gc_adjust_memory_usage rb_gc_disable rb_gc_enable rb_gc_mark_maybe rb_get_kwargs rb_hash
    rb_hash_bulk_insert rb_hash_delete rb_hash_delete_if rb_hash_fetch rb_hash_has_key rb_hash_keys
    rb_hash_set_ifnone rb_hash_size rb_hash_size_num rb_hash_update_by rb_hash_values rb_id2str rb_id2sym
    rb_ident_hash_new rb_inspect rb_int2big rb_int2inum rb_integer_unpack rb_interned_str rb_interned_str_cstr
    rb_is_attrset_id rb_is_class_id rb_is_const_id rb_is_global_id rb_is_instance_id rb_is_local_id rb_isalnum
    rb_isalpha rb_isdigit rb_islower rb_isupper rb_isxdigit rb_keyword_given_p rb_loaderror rb_locale_encoding
    rb_locale_str_new rb_locale_str_new_cstr rb_memerror rb_memhash rb_name_error rb_need_block
    rb_notimplement rb_obj_encoding rb_obj_id rb_obj_is_instance_of rb_obj_is_proc rb_pipe rb_range_beg_len
    rb_range_new rb_range_values rb_reserved_fd_p rb_scan_args_kw rb_str_append rb_str_buf_append rb_str_catf
    rb_str_cmp rb_str_concat rb_str_conv_enc rb_str_dump rb_str_equal rb_str_export rb_str_export_locale
    rb_str_inspect rb_str_length rb_str_locktmp rb_str_new_shared rb_str_new_static rb_str_offset rb_str_scrub
    rb_str_split rb_str_strlen rb_str_subseq rb_str_times rb_str_tmp_new rb_str_to_interned_str rb_str_to_inum
    rb_str_unlocktmp rb_str_vcatf rb_sym_to_s rb_sys_fail_str rb_syserr_fail rb_syserr_fail_str
    rb_time_interval rb_time_nano_new rb_time_new rb_time_num_new rb_time_timespec rb_time_timespec_interval
    rb_time_timespec_new rb_time_timeval rb_time_utc_offset rb_timespec_now rb_tolower rb_toupper
    rb_typeddata_is_kind_of rb_uint2big rb_uint2inum rb_update_max_fd rb_usascii_str_new
    rb_usascii_str_new_cstr rb_vsprintf rb_warning_category_enabled_p rb_yield_splat ruby_malloc_size_overflow
    ruby_native_thread_p ruby_scan_digits ruby_scan_hex ruby_scan_oct ruby_stack_check ruby_strtod
  ].freeze
  # Each hands back a value the closed host does not hold: a constant or a
  # class by a name (rb_const_get and rb_path2class are closed for a literal
  # one, which the manifest lists in "paths"), the code of a string, a value
  # thrown or rescued wherever the program raised it, a new class, the class
  # of a value where the extension also allocates, an ID the extension computed.
  # rb_errinfo is closed by a rule of its own ("errinfo"): what it answers is
  # an exception a callback raised, which the program's raises make. Those from rb_arithmetic_sequence_extract on
  # run code of the program's, or hand back a class, a module or an object of a class the C does not name.
  HOST_OPEN_API = %w[
    rb_const_get rb_const_get_at rb_path2class rb_eval_string rb_catch rb_throw rb_rescue rb_rescue2 rb_class_new
    rb_obj_class sp_cext_scanned_sym2id rb_errinfo
    rb_arithmetic_sequence_extract rb_ary_to_ary rb_call_super rb_catch_obj rb_check_array_type
    rb_check_convert_type rb_check_funcall rb_check_hash_type rb_check_id rb_check_symbol_cstr
    rb_check_to_float rb_check_to_int rb_class_new_instance rb_class_real rb_class_superclass rb_cmperr
    rb_complex_imag rb_complex_new rb_complex_real rb_const_defined_at rb_convert_type rb_cv_get rb_cv_set
    rb_cvar_defined rb_cvar_get rb_cvar_set rb_define_class_id rb_each rb_enumerator_size_func
    rb_enumeratorize rb_enumeratorize_with_size rb_eval_string_protect rb_exit rb_file_open rb_file_open_str
    rb_frame_this_func rb_funcall_passing_block rb_funcall_with_block rb_funcallv_kw rb_funcallv_public
    rb_get_path rb_gv_get rb_gv_set rb_intern_enc_ rb_intern_str rb_io_addstr rb_io_ascii8bit_binmode
    rb_io_binmode rb_io_check_byte_readable rb_io_check_char_readable rb_io_check_closed
    rb_io_check_initialized rb_io_check_io rb_io_check_readable rb_io_check_writable rb_io_close
    rb_io_closed_p rb_io_descriptor rb_io_eof rb_io_flush rb_io_get_io rb_io_get_write_io rb_io_getbyte
    rb_io_gets rb_io_maybe_wait rb_io_maybe_wait_readable rb_io_maybe_wait_writable rb_io_mode rb_io_path
    rb_io_print rb_io_printf rb_io_puts rb_io_set_nonblock rb_io_set_timeout rb_io_stdio_file
    rb_io_synchronized rb_io_taint_check rb_io_timeout rb_io_ungetbyte rb_io_ungetc rb_io_wait
    rb_io_wait_readable rb_io_wait_writable rb_io_write rb_ivar_count rb_ivar_foreach rb_make_backtrace
    rb_make_exception rb_marshal_dump rb_marshal_load rb_method_boundp rb_mod_ancestors rb_mod_method_arity
    rb_mod_module_eval rb_mod_name rb_mod_remove_const rb_module_new rb_mutex_lock rb_mutex_locked_p
    rb_mutex_new rb_mutex_sleep rb_mutex_synchronize rb_mutex_trylock rb_mutex_unlock rb_nogvl
    rb_obj_call_init rb_obj_call_init_kw rb_obj_clone rb_obj_dup rb_obj_hide rb_obj_init_copy
    rb_obj_instance_eval rb_obj_instance_variables rb_obj_method rb_obj_method_arity rb_p rb_path_to_class
    rb_prepend_module rb_proc_call rb_proc_call_kw rb_proc_call_with_block rb_proc_new rb_rational_den
    rb_rational_num rb_reg_last_match rb_reg_match rb_reg_match_last rb_reg_match_post rb_reg_match_pre
    rb_reg_new_str rb_reg_nth_match rb_reg_options rb_reg_quote rb_reg_regcomp rb_require rb_set_end_proc
    rb_singleton_class rb_str_encode_ospath rb_str_format rb_str_to_str rb_struct_alloc rb_struct_aref
    rb_struct_aset rb_struct_getmember rb_struct_members rb_struct_s_members rb_struct_size rb_sym2id
    rb_syserr_new rb_syserr_new_str rb_thread_call_with_gvl rb_thread_check_ints rb_thread_create
    rb_thread_current rb_thread_fd_close rb_thread_fd_writable rb_thread_local_aref rb_thread_local_aset
    rb_thread_lock_native_thread rb_thread_schedule rb_thread_wait_fd rb_throw_obj rb_to_encoding
    rb_to_encoding_index rb_to_float rb_to_id rb_to_int rb_to_symbol rb_wait_for_single_fd rb_yield_block
    sp_cext_array_const_ptr sp_cext_array_ptr sp_cext_basic sp_cext_call_super sp_cext_callback_proc
    sp_cext_class_of sp_cext_convert_must sp_cext_data_slot sp_cext_direct_value_p sp_cext_enc_asciicompat
    sp_cext_fast_array_len sp_cext_fast_ary_entry sp_cext_fast_check_type sp_cext_fast_check_typeddata
    sp_cext_fast_class_of sp_cext_fast_data_slot sp_cext_fast_data_type sp_cext_fast_float_new
    sp_cext_fast_ll2inum sp_cext_fast_num2dbl sp_cext_fast_num2int sp_cext_fast_num2ll sp_cext_fast_num2long
    sp_cext_fast_num2uint sp_cext_fast_num2ull sp_cext_fast_num2ulong sp_cext_fast_obj_class
    sp_cext_fast_string_len sp_cext_fast_string_ptr sp_cext_fast_type sp_cext_fast_ull2inum sp_cext_fixnum_in
    sp_cext_flags_change sp_cext_flonum_of sp_cext_flonum_value sp_cext_known_data sp_cext_known_type
    sp_cext_open_file sp_cext_prepend_module sp_cext_rdata sp_cext_stamp_cls sp_cext_stamp_of
    sp_cext_stamped_p sp_cext_stdio sp_cext_str_encode sp_cext_str_marker_has_hdr sp_cext_string_of
    sp_cext_string_value sp_cext_string_value_cstr sp_cext_string_value_ptr sp_cext_typeddata_p
  ].freeze
  # Types and function-pointer typedefs the headers declare with a parameter list
  HOST_API_TYPES = %w[rb_block_call_func rb_unblock_function_t].freeze
  # The functions of the API that send a method by its ID: where the argument
  # count stands (none for rb_apply and its kin, whose Array holds the
  # arguments), whether the call hands on a block (nil: when there is one),
  # and how many arguments the function takes itself (rb_funcall as many
  # more as it sends).
  SENDS = {"rb_funcall" => [2, false, nil], "rb_funcallv" => [2, false, 4], "rb_funcallv_public" => [2, false, 4],
           "rb_funcallv_kw" => [2, false, 5], "rb_check_funcall" => [2, false, 4], "rb_apply" => [nil, false, 3],
           "rb_block_call" => [2, true, 6], "rb_funcall_with_block" => [2, nil, 5],
           "rb_funcall_passing_block" => [2, nil, 4]}.freeze
  # Those that send a method of a fixed name: the name, where the count
  # stands, and the argument that is the block (nil: one it hands on, false: none).
  NAMED_SENDS = {"rb_class_new_instance" => ["new", 0, false], "rb_proc_call_with_block" => ["call", 1, 3], "rb_obj_call_init" => ["initialize", 1, nil],
                 "rb_obj_call_init_kw" => ["initialize", 1, nil]}.freeze
  # Those that take an ID for a name and call no method by it: where it stands.
  NAMING = {"rb_const_get" => 1, "rb_const_get_at" => 1, "rb_const_defined" => 1, "rb_const_defined_at" => 1, "rb_ivar_get" => 1,
            "rb_ivar_set" => 1, "rb_ivar_defined" => 1, "rb_cvar_get" => 1, "rb_cvar_set" => 1, "rb_method_boundp" => 1,
            "rb_obj_method_arity" => 1, "rb_mod_method_arity" => 1, "rb_respond_to" => 1, "rb_obj_respond_to" => 1, "rb_struct_getmember" => 1, "rb_thread_local_aref" => 1,
            "rb_thread_local_aset" => 1, "rb_id2name" => 0, "rb_id2str" => 0, "rb_id2sym" => 0, "rb_name_error" => 0}.freeze
  # How many arguments a method takes is read off a Method of it. Of any name the program can make that is one of each
  # of its methods, so the names the scan ties to these calls, in the form "a", are named to the compiler.
  ARITY = {"rb_obj_method_arity" => "r.method(a0).arity", "rb_mod_method_arity" => "r.instance_method(a0).arity"}.freeze
  SCANNED = ["rb_class_new_instance_kw", "rb_intern", "rb_intern2", *SENDS.keys,
             *%w[rb_gv_get rb_gv_set rb_iv_get rb_iv_set rb_ivar_get rb_ivar_set rb_ivar_defined rb_const_get rb_const_get_at rb_const_defined
                 rb_const_defined_at rb_eval_string rb_path2class]].freeze
  # A C string that may name a constant, whole or as a path
  CONSTANT_TEXT = /\A"[A-Z][A-Za-z_0-9]*(?:::[A-Z][A-Za-z_0-9]*)*"\z/
  # A name without the @ is a hidden ivar ("status", sqlite3's "-instances"):
  # kept where no Ruby code reads it, so it needs no stub. As an ID, only the
  # one that cannot name a method is known to be meant so.
  HIDDEN_IVAR = /\A-[A-Za-z_][A-Za-z_0-9]*\z/
  # An ID of a name the program makes while it runs, SYM2ID of a Symbol among
  # them: a call through that ID is sent as Ruby sends a computed name, over
  # the methods the program defines.
  COMPUTED_IDS = %w[SYM2ID sp_cext_scanned_sym2id rb_to_id rb_check_id rb_sym2id rb_intern_str rb_intern_enc_].freeze
  ENUMERATORS = %w[rb_enumeratorize rb_enumeratorize_with_size].freeze
  # The functions that register a method of a function.
  DEFINERS = %w[rb_define_method rb_define_private_method rb_define_protected_method rb_define_singleton_method
                rb_define_module_function].freeze
  IDENTIFIER = /\A[A-Za-z_][A-Za-z_0-9]*\z/
  # The ID of a one-character operator, which C may spell as the character
  OPERATOR_ID = /\A'[-+*\/%<>!~^&|`]'\z/

  # The name when this is the call rb_intern("name") or rb_intern2("name", length), or an operator's character, and nothing else
  def interned(tokens)
    return tokens[0][1] if tokens.length == 1 && tokens[0].match?(OPERATOR_ID)
    return nil unless tokens.length > 3 && %w[rb_intern rb_intern2].include?(tokens[0]) && tokens[1] == "(" && tokens[-1] == ")"
    strings = tokens[2...-1]
    size = nil
    if tokens[0] == "rb_intern2"
      return nil unless strings.length > 2 && strings[-2] == "," && strings[-1].match?(/\A[0-9]+\z/)
      size = strings[-1].to_i
      strings = strings[0...-2]
    end
    return nil unless strings.all? { |t| t.start_with?('"') }
    name = c_string(strings)
    size ? name.byteslice(0, size) : name
  end

  # The names C sends, and how: each send as [name, form], the form the count
  # of its arguments or "*" (known only when it runs), with "&" for a block
  # and "k" for keywords in the last argument.
  #
  # An ID mostly stands in a variable that rb_intern("name") alone fills and
  # that calls alone read. Such a variable's names go with its own calls'
  # forms. What else happens to an ID (it is passed on, compared, kept in a
  # struct) makes its names open: they go with the forms of all calls whose
  # ID this cannot follow, and so do the forms of a variable that other code
  # may fill (a parameter, one whose address is taken). The variables are told
  # by their name over all of an extension's sources: two of one name count as
  # one.
  class Sends
    def initialize
      @sends = []; @open_names = []; @open_forms = []
      @names = {}; @forms = {}
      @open = {}     # those that may hold other names than the ones seen here
      @passed = {}   # those whose names go on to calls through another variable
      @enumerators = []; @methods = {}
      # the names, and the variables with names, that become Symbols; the forms of the sends of these
      @symbols = []; @symbol_ids = {}; @symbol_forms = []
    end

    # [names, form] for each Enumerator of the method that runs: the names the C function that makes it is
    # defined by (none for a helper of such functions), and the form of the call that walks it
    def enumerators
      @enumerators.uniq.map { |function, form| [@methods.fetch(function.to_s, []).uniq, form] }
    end

    def read(tokens)
      settled = {}; depth = 0
      tokens.each_with_index do |t, i|
        depth += t == "{" ? 1 : t == "}" ? -1 : 0
        declaration(tokens, i, settled, depth) if t == "ID"
      end
      tokens.each_with_index do |t, i|
        next unless tokens[i + 1] == "("
        call(tokens, i, settled) if CextRecord::SENDS.key?(t)
        named(tokens, i) if CextRecord::NAMED_SENDS.key?(t)
        naming(tokens, i, settled) if CextRecord::NAMING.key?(t)
        instance(tokens, i) if t == "rb_class_new_instance_kw"
        enumerator(tokens, i) if CextRecord::ENUMERATORS.include?(t)
        method(tokens, i) if CextRecord::DEFINERS.include?(t)
      end
      tokens.each_with_index do |t, i|
        next if settled[i]
        if %w[rb_intern rb_intern2].include?(t) && tokens[i + 1] == "("
          args, close = CextRecord.arguments(tokens, i + 2)
          name = CextRecord.interned(tokens[i..close])
          (symbol?(tokens, i - 1, close + 1) ? @symbols : @open_names) << name if name
        elsif @names.key?(t)
          occurrence(tokens, i, settled)
        end
      end
    end

    # [sends, names, forms]: the last two are the open ones
    def table
      sends = @sends.dup; names = @open_names.dup; forms = @open_forms.dup
      @names.each do |variable, own|
        if @open[variable] || own.empty?
          names.concat(own); forms.concat(@forms[variable])
        else
          own.uniq.each { |name| @forms[variable].uniq.each { |form| sends << [name, form] } }
          names.concat(own) if @passed[variable]
        end
      end
      symbols = @symbols + @symbol_ids.keys.flat_map { |variable| @names.fetch(variable, []) }
      @symbol_forms.uniq.each { |form| symbols.uniq.each { |name| sends << [name, form] } }
      [sends.uniq.sort, names.uniq.sort, forms.uniq.sort]
    end

    private

    def variable(name)
      return if @names.key?(name)
      @names[name] = []; @forms[name] = []
    end

    # ID2SYM of the ID between the two places: a Symbol sends nothing
    def symbol?(tokens, before, after)
      tokens[before] == "(" && tokens[after] == ")" && tokens[after + 1] == "<" && tokens[after + 2] == "<" && tokens[after + 3] == "8"
    end

    # `ID a, b = rb_intern("b");` declares variables; `ID name` in a parameter list, a pointer and an array are open
    def declaration(tokens, i, settled, depth)
      parameter = parameter?(tokens, i, depth)
      at = i + 1
      loop do
        at += 1 while %w[const volatile].include?(tokens[at])
        unless tokens[at].to_s.match?(CextRecord::IDENTIFIER)
          @open[tokens[at + 1]] = true if tokens[at] == "*"
          return
        end
        name = tokens[at]
        variable(name)
        settled[at] = true
        following = tokens[at + 1]
        if parameter || !["=", ",", ";"].include?(following)
          @open[name] = true
          return
        end
        at = following == "=" ? value(tokens, at + 2, name, settled) : at + 1
        return unless tokens[at] == ","
        at += 1
      end
    end

    QUALIFIERS = %w[const volatile register static extern auto _Atomic __thread _Thread_local thread_local
                    constexpr].freeze
    STORAGE = %w[static extern typedef].freeze
    ATTRIBUTES = %w[__attribute__ __attribute __declspec __asm__ __asm asm].freeze

    # Is the type at i a parameter's, `(const ID name, ...)` or `f(name) ID name; {` of an old-style definition?
    def parameter?(tokens, i, depth)
      at = i - 1; stored = false
      loop do
        while at >= 0 && QUALIFIERS.include?(tokens[at])
          stored ||= STORAGE.include?(tokens[at])
          at -= 1
        end
        break unless at > 0 && [")", "]"].include?(tokens[at])
        start = opening(tokens, at)
        break unless tokens[at] == "]" || ATTRIBUTES.include?(tokens[start - 1])
        at = tokens[at] == "]" ? start - 1 : start - 2
      end
      return true if at >= 0 && ["(", ","].include?(tokens[at])
      return false if stored || !depth.zero?
      # the declarations between the names' `)` and the body
      while at > 0 && tokens[at] == ";"
        at -= 1
        until at < 0 || [";", "{", "}"].include?(tokens[at])
          return false if STORAGE.include?(tokens[at])
          after = tokens[at + 1]
          break if tokens[at] == ")" && after.match?(CextRecord::IDENTIFIER) && !ATTRIBUTES.include?(after)
          at = opening(tokens, at) if [")", "]"].include?(tokens[at])
          at -= 1
        end
      end
      at > 0 && tokens[at] == ")"
    end

    # where the bracket opens that closes at this place
    def opening(tokens, at)
      depth = 0
      while at > 0
        depth += 1 if [")", "]", "}"].include?(tokens[at])
        depth -= 1 if ["(", "[", "{"].include?(tokens[at])
        return at if depth.zero?
        at -= 1
      end
      0
    end

    # Is the assignment from i to stop a statement, whose value nothing takes?
    def statement?(tokens, i, stop)
      return false unless [nil, ";", "{", "}", ")", ":", ",", "else", "do"].include?(i > 0 ? tokens[i - 1] : nil)
      return false unless [";", ","].include?(tokens[stop])
      return false if tokens[stop, 3] == [";", "}", ")"]   # (the value of `({ ... })`)
      at = i - 1
      until at < 0 || [";", "{", "}"].include?(tokens[at])
        return false if ["(", "["].include?(tokens[at])
        at = opening(tokens, at) if [")", "]"].include?(tokens[at])
        at -= 1
      end
      at < 1 || tokens[at] != "{" || tokens[at - 1] != "="
    end

    # what is assigned from here on; answers where it ends
    def value(tokens, from, name, settled)
      depth = 0; at = from
      while at < tokens.length
        t = tokens[at]
        break if depth == 0 && [";", ",", ")", "}"].include?(t)
        depth += 1 if ["(", "[", "{"].include?(t)
        depth -= 1 if [")", "]", "}"].include?(t)
        at += 1
      end
      literal = CextRecord.interned(tokens[from...at])
      if literal
        @names[name] << literal
        settled[from] = true
      elsif !["0", "NULL"].include?(tokens[from...at].join)
        @open[name] = true
      end
      at
    end

    def occurrence(tokens, i, settled)
      name = tokens[i]
      return @symbol_ids[name] = true if symbol?(tokens, i - 1, i + 1)
      member = i > 0 && (tokens[i - 1] == "." || (tokens[i - 1] == ">" && tokens[i - 2] == "-"))
      if !member && tokens[i + 1] == "=" && tokens[i + 2] != "="
        stop = value(tokens, i + 2, name, settled)
        @passed[name] = true unless statement?(tokens, i, stop)
      elsif member || tokens[i - 1] == "&"
        @open[name] = true
      else
        @passed[name] = true
      end
    end

    def count_form(argument)
      count = argument.to_a.join
      count.match?(/\A[0-9]+\z/) ? count.to_i.to_s : "*"
    end

    # rb_funcallv_kw and its kin: the forms without and with keywords, by the flag
    def keyword_forms(form, flag)
      return [form] if flag == ["0"] || form == "0"
      [form, form + "k"]
    end

    # Qnil as the headers spell it
    def none?(argument)
      argument.to_a.join.delete("()") == "VALUE0x08"
    end

    def named(tokens, i)
      name, count, block = CextRecord::NAMED_SENDS[tokens[i]]
      args, = CextRecord.arguments(tokens, i + 2)
      # a declaration has no count
      return if args[count].to_a.length > 1 && args[count][0] == "int"
      form = count_form(args[count])
      forms = tokens[i] == "rb_obj_call_init_kw" ? keyword_forms(form, args[3]) : [form]
      forms.each { |f| @sends << [name, f] }
      @sends << [name, form + "&"] unless block == false || (block && none?(args[block]))
    end

    def instance(tokens, i)
      args, = CextRecord.arguments(tokens, i + 2)
      return if args[0].to_a.length > 1 && args[0][0] == "int"
      form = count_form(args[0])
      keyword_forms(form, args[3]).each { |f| @sends << ["new", f] } if form == "*"
    end

    # rb_define_method(class, "name", function, arity)
    def method(tokens, i)
      args, = CextRecord.arguments(tokens, i + 2)
      return unless args.length == 4 && !args[1].empty? && args[1].all? { |t| t.start_with?('"') }
      function = args[2].reverse.find { |t| t.match?(CextRecord::IDENTIFIER) }
      (@methods[function] ||= []) << CextRecord.c_string(args[1]) if function
    end

    # An Enumerator calls the method it is made of when it is walked, with a block: a method by a literal name,
    # the running one (Qnil, rb_frame_this_func), or one of a variable's. What else is a Symbol: any the C makes.
    def enumerator(tokens, i)
      args, = CextRecord.arguments(tokens, i + 2)
      return if args[2].to_a.length > 1 && args[2][0] == "int"
      form = count_form(args[2]) + "&"
      method = args[1]
      at = method.index { |t| %w[rb_intern rb_intern2].include?(t) }
      name = at && CextRecord.interned(method[at..CextRecord.closing(method, at + 2)])
      variables = method.select { |t| t.match?(CextRecord::IDENTIFIER) && @names.key?(t) }
      if name
        @sends << [name, form]
      elsif none?(method) || method.include?("rb_frame_this_func")
        @enumerators << [function_around(tokens, i), form]
      elsif !variables.empty?
        variables.each { |v| @forms[v] << form }
      else
        @open_forms << form
        @symbol_forms << form
      end
    end

    # The name of the function whose body holds the place: of `name(...) {`, the outermost brace after a parameter
    # list. nil for a head of another form.
    def function_around(tokens, i)
      depth = 0; opening = nil
      (i - 1).downto(1) do |at|
        case tokens[at]
        when "}" then depth += 1
        when "{"
          if depth > 0
            depth -= 1
          elsif tokens[at - 1] == ")"
            opening = at
          end
        end
      end
      return nil unless opening
      nested = 0
      head = (opening - 1).downto(1).find do |at|
        nested += 1 if tokens[at] == ")"
        nested -= 1 if tokens[at] == "("
        nested.zero?
      end
      tokens[head - 1] if head
    end

    # an ID that only names a constant, a variable or a method to ask about stays closed
    def naming(tokens, i, settled)
      args, = CextRecord.arguments(tokens, i + 2)
      position = CextRecord::NAMING[tokens[i]]
      id = args[position]
      return unless id
      variable = id.length == 1 && id[0].match?(CextRecord::IDENTIFIER)
      literal = CextRecord.interned(id)
      settled[i + 2 + args.first(position).sum { |arg| arg.length + 1 }] = true if variable || literal
      if tokens[i] == "rb_id2sym"
        @symbols << literal if literal
        @symbol_ids[id[0]] = true if variable
      end
      return unless CextRecord::ARITY.key?(tokens[i])
      if literal
        @sends << [literal, "a"]
      elsif variable
        variable(id[0])
        @forms[id[0]] << "a"
      else
        @open_forms << "a"
      end
    end

    def call(tokens, i, settled)
      count, block, = CextRecord::SENDS[tokens[i]]
      args, = CextRecord.arguments(tokens, i + 2)
      id = args[1]
      return unless id
      form = count ? count_form(args[count]) : "*"
      forms = block ? [form + "&"] : [form]
      forms << form + "&" if block.nil? && !none?(args[4])
      forms = keyword_forms(form, args[4]) if tokens[i] == "rb_funcallv_kw"
      at = i + 2 + args[0].length + 1
      literal = CextRecord.interned(id)
      if literal
        forms.each { |f| @sends << [literal, f] }
        settled[at] = true
      elsif id.length == 1 && id[0].match?(CextRecord::IDENTIFIER)
        variable(id[0])
        @forms[id[0]].concat(forms)
        settled[at] = true
      else
        @open_forms.concat(forms)
        @open_names.concat(id.grep(CextRecord::OPERATOR_ID).map { |t| t[1] })
      end
    end
  end

  # The lines whose RARRAY_PTR the source may write through. Each use is followed as far as this sees it: an element
  # that is read, a call that only reads, and a variable of the function that is used in these ways alone. All else
  # counts as a write: an address that is taken, a pointer that is returned, kept in a struct or handed on.
  class ArrayPointers
    READERS = [*SENDS.keys, *NAMED_SENDS.keys, "rb_ary_new_from_values", "rb_ary_cat", "rb_yield_values2",
               "rb_hash_bulk_insert", "rb_scan_args"].freeze
    # (from their second argument)
    COPIES = %w[memcpy memmove memcmp __builtin___memcpy_chk __builtin___memmove_chk].freeze
    CONTROL = %w[if while for switch sizeof].freeze

    def initialize(tokens, cxx)
      @tokens = tokens; @cxx = cxx
    end

    # `sp_cext_array_ptr((VALUE)(a), 0 * 12)`
    def written
      lines = []
      @tokens.each_with_index do |t, i|
        next unless t == "sp_cext_array_ptr" && @tokens[i + 1] == "("
        last = CextRecord.closing(@tokens, i + 2)
        @followed = []
        lines << @tokens[last - 1].to_i unless pointer?(i, last)
      end
      lines.uniq.sort
    end

    private

    # is the pointer that these tokens make only read through?
    def pointer?(first, last)
      before = @tokens[first - 1]; second = @tokens[first - 2]; after = @tokens[last + 1]; following = @tokens[last + 2]
      return element?(first, CextRecord.closing(@tokens, last + 2)) if after == "["
      return pointer?(first, last + 2) if ["+", "-"].include?(after) && following == after
      return element?(first - 1, last) if before == "*"
      return pointer?(first - 2, last) if ["+", "-"].include?(before) && second == before
      if before == ")"
        open = opening(first - 1)
        cast = @tokens[(open + 1)...(first - 1)]
        return pointer?(open, last) if cast == ["VALUE", "*"] || cast == ["const", "VALUE", "*"]
        before = ";" if CONTROL.include?(@tokens[open - 1])
      end
      if [";", "{", "}", "else", "do"].include?(before)
        return true if [";", ")"].include?(after) || (["+", "-"].include?(after) && following == "=")
        return after == "=" && following != "="
      end
      return second == before && [")", ";", "&", "|"].include?(after) if ["&", "|"].include?(before)
      return true if ["<", ">", "!"].include?(before) && second != before
      return true if before == "=" && ["=", "!", "<", ">"].include?(second)
      return true if ["<", ">", "?", "!"].include?(after) || (after == "=" && following == "=")
      return true if ["&", "|"].include?(after) && following == after
      return pointer?(first, operand_end(last + 1)) if ["+", "-"].include?(after) && following != "="
      if before == "="
        ends = [";", ","].include?(after) || (after == ")" && CONTROL.include?(@tokens[opening(first) - 1]))
        return ends && variable?(first - 2)
      end
      return false unless ["(", ","].include?(before) && [")", ",", "=", ";"].include?(after)
      open = before == "(" ? first - 1 : opening(first)
      callee = open > 0 ? @tokens[open - 1] : ""
      return true if CONTROL.include?(callee)
      return true if READERS.include?(callee) || (COPIES.include?(callee) && open != first - 1)
      return false if callee.match?(IDENTIFIER) && callee != "return"
      before == "(" && after == ")" && ![")", "]", ">"].include?(callee) && pointer?(first - 1, last + 1)
    end

    # is the element that these tokens name only read?
    def element?(first, last)
      before = @tokens[first - 1]; after = @tokens[last + 1]; following = @tokens[last + 2]
      if before == "(" && after == ")" && !@tokens[first - 2].match?(/\A(?:\w+|\)|\])\z/)
        return element?(first - 1, last + 1)
      end
      # (StringValuePtr, which puts nothing into the Array: include/ruby/spinel_record.h)
      return true if before == "&" && @tokens[first - 3] == "sp_cext_string_of"
      return false if before == "&" && @tokens[first - 2] != "&"
      return false if ["+", "-"].include?(before) && @tokens[first - 2] == before
      return false if @cxx && reference?(first, last)
      return false if ["[", "."].include?(after) || (after == "=" && following != "=")
      return true unless %w[+ - * / % & | ^ < >].include?(after)
      return false if following == "=" && !["<", ">"].include?(after)
      return false if following == after && ["+", "-"].include?(after)
      !(following == after && @tokens[last + 3] == "=")
    end

    # C++ may take the element by reference: `VALUE &e = p[0]`, a function other than the API's
    def reference?(first, last)
      before = @tokens[first - 1]
      return @tokens[first - 3] == "&" if before == "="
      return false unless ["(", ","].include?(before) && [")", ","].include?(@tokens[last + 1])
      callee = @tokens[(before == "(" ? first - 1 : opening(first)) - 1]
      return callee == ">" if !callee.match?(IDENTIFIER) || CONTROL.include?(callee)
      !callee.match?(/\A(?:return\z|rb_|sp_cext_)/)
    end

    # the variable that is given the pointer: one of the function's own, and each of its uses
    def variable?(at)
      name = @tokens[at]
      from, to = function_around(at)
      return false unless from && name.match?(IDENTIFIER)
      return true if @followed.include?([name, from])
      @followed << [name, from]
      uses = (from..to).select do |i|
        @tokens[i] == name && @tokens[i - 1] != "." && !(@tokens[i - 1] == ">" && @tokens[i - 2] == "-")
      end
      declared = uses.select { |i| declaration?(i) }
      !declared.empty? && (uses - declared).all? { |i| pointer?(i, i) }
    end

    # `VALUE *a = ..., *name = ...;`
    def declaration?(at)
      return false unless @tokens[at - 1] == "*" && ["=", ",", ";"].include?(@tokens[at + 1])
      return false unless ["VALUE", ",", "const"].include?(@tokens[at - 2])
      head = at - 1
      depth = 0
      while head > 0
        t = @tokens[head - 1]
        break if depth == 0 && ["(", "{", "}", ";"].include?(t)
        depth += 1 if [")", "]", "}"].include?(t)
        depth -= 1 if ["(", "[", "{"].include?(t)
        head -= 1
      end
      head += 1 while ["const", "register"].include?(@tokens[head])
      @tokens[head] == "VALUE"
    end

    # the bracket that opens what the token is in, or ends
    def opening(at)
      depth = 0
      at -= 1
      while at > 0
        depth += 1 if [")", "]", "}"].include?(@tokens[at])
        if ["(", "[", "{"].include?(@tokens[at])
          return at if depth == 0
          depth -= 1
        end
        at -= 1
      end
      0
    end

    # the last token of the sum that goes on here
    def operand_end(at)
      depth = 0
      while at < @tokens.length
        t = @tokens[at]
        return at - 1 if depth == 0 && [",", ")", ";", "]", "}", "?", ":", "<", ">", "=", "!", "&", "|"].include?(t)
        depth += 1 if ["(", "[", "{"].include?(t)
        depth -= 1 if [")", "]", "}"].include?(t)
        at += 1
      end
      at - 1
    end

    # the outermost braces around the place
    def function_around(at)
      unless @bodies
        @bodies = []
        depth = 0; from = 0
        @tokens.each_with_index do |t, i|
          if t == "{"
            from = i if depth == 0
            depth += 1
          elsif t == "}"
            depth -= 1
            @bodies << [from, i] if depth == 0
          end
        end
      end
      @bodies.find { |from, to| from < at && at < to }
    end
  end

  def scan(text, sends = nil)
    tokens = source_only(text).scan(TOKEN)
    sends&.read(tokens)
    names = []; arities = []; ivars = []; evals = []; constants = false; computed = false; spread = false
    paths = []; host_open = []
    ivar_ids = false; ivar_defined = false; const_defined = false; constructors = []; globals = []
    tokens.each_with_index do |t, i|
      if %w[asm __asm __asm__].include?(t)
        position = i + 1
        position += 1 while %w[volatile __volatile__ __volatile goto inline __inline__].include?(tokens[position])
        code, = tokens[position] == "(" ? arguments(tokens, position + 1) : [[]]
        hidden = code.flatten.select { |word| word.start_with?('"') }.join.scan(/[A-Za-z_][A-Za-z_0-9]*/).grep(RUBY_API)
        raise Refusal, "scanner: inline assembly naming #{hidden.first} is outside the recorder subset" unless hidden.empty?
      end
      computed = true if COMPUTED_IDS.include?(t)
      next unless SCANNED.include?(t)
      raise Refusal, "#{t}: taking an API function address is outside the literal scanner subset" unless tokens[i+1] == "("
      args, = arguments(tokens, i+2)
      if SENDS.key?(t)
        count, block, expected = SENDS[t]
        if count
          literal = args[count].to_a.join
          exact = literal.match?(/\A[0-9]+\z/)
          expected = 3 + Integer(literal, 10) if exact && t == "rb_funcall"
          raise Refusal, "#{t}: argument count does not match literal arity" if exact && args.length != expected
          raise Refusal, "#{t}: invalid argument count" if !exact && (t == "rb_funcall" ? args.length < 3 : args.length != expected)
          exact ? arities << Integer(literal, 10) : spread = true
        else
          raise Refusal, "#{t}: invalid argument count" unless args.length == expected
          spread = true
        end
        next
      end
      case t
      when "rb_class_new_instance_kw"
        raise Refusal, "#{t}: invalid argument count" unless args.size == 4
        next unless args[0].join.match?(/\A[0-9]+\z/)   # (Sends has those)
        count = Integer(args[0].join, 10)
        raise Refusal, "#{t}: too many arguments" if count > 15
        constructors << count
      when "rb_intern", "rb_intern2"
        raise Refusal, "#{t}: invalid argument count" unless args.length == (t == "rb_intern2" ? 2 : 1)
        size = t == "rb_intern2" ? args[1] : ["0"]
        unless !args[0].empty? && args[0].all? { |word| word.start_with?('"') } && size.length == 1 && size[0] =~ /\A[0-9]+\z/
          computed = true
          next
        end
        value = c_string(args[0], t)
        if t == "rb_intern2"
          len = Integer(size[0], 10)
          raise Refusal, "rb_intern2: length exceeds string literal" if len > value.bytesize
          value = value.byteslice(0, len)
        end
        names << value
      when "rb_iv_get", "rb_iv_set"
        raise Refusal, "#{t}: invalid argument count" unless args.length == (t == "rb_iv_get" ? 2 : 3)
        unless args[1].all? { |word| word.start_with?('"') }
          computed = ivar_ids = true
          next
        end
        name = c_string(args[1], t)
        ivars << name if name.start_with?("@") || !name.match?(/\A-?[A-Za-z_][A-Za-z_0-9]*\z/)
      when "rb_ivar_get", "rb_ivar_set", "rb_ivar_defined"
        raise Refusal, "#{t}: invalid argument count" unless args.length == (t == "rb_ivar_set" ? 3 : 2)
        name = interned(args[1])
        ivar_ids = true unless name
        ivar_defined = true if t == "rb_ivar_defined" && !name.to_s.match?(HIDDEN_IVAR)
      when "rb_gv_get", "rb_gv_set"
        raise Refusal, "#{t}: expected a literal name" unless args[0].all? { |word| word.start_with?('"') }
        name = "$" + c_string(args[0], t).delete_prefix("$")
        globals << (t == "rb_gv_get" ? [name, 0] : ["#{name} = a0", 1])
      when "rb_eval_string"
        raise Refusal, "rb_eval_string: expected a literal string" unless args.length == 1
        evals << c_string(args[0], t)
      when "rb_const_get", "rb_const_get_at"
        constants = true
        # (by a literal name, `rb_intern("Racc")`, the host looks up that constant alone)
        id = args[1] || []
        if id.length == 4 && %w[rb_intern rb_intern_const].include?(id[0]) && id[1] == "(" && id[3] == ")" && id[2].start_with?('"')
          (paths << c_string([id[2]], t)) rescue host_open << "#{t} of a name outside the literal subset"
        else
          host_open << "#{t} of a computed name"
        end
      when "rb_const_defined", "rb_const_defined_at"
        const_defined = true
      when "rb_path2class"
        raise Refusal, "rb_path2class: invalid argument count" unless args.length == 1
        if args[0].all? { |a| a.start_with?('"') }
          (paths << c_string(args[0], t)) rescue host_open << "rb_path2class of a path outside the literal subset"
        else
          host_open << "rb_path2class of a computed path"
        end
      end
    end
    # ID-based ivar operations use the literal intern pool as well. Conservatively
    # include every @name; their receiver is intentionally boxed and polymorphic.
    ivars.concat(names.select { |n| n.start_with?("@") && !n.start_with?("@@") })
    ivars.each do |name|
      raise Refusal, "invalid literal instance variable #{name.inspect}" unless name =~ /\A@[A-Za-z_][A-Za-z_0-9]*\z/
    end
    functions = function_calls(tokens); registered = registered_functions(tokens)
    [names.uniq.sort, arities.uniq.sort,
     {"ivars" => ivars.uniq.sort, "evals" => evals.uniq.sort, "constant_reads" => constants, "computed_ids" => computed,
      "ivar_ids" => ivar_ids, "ivar_defined" => ivar_defined, "spread_sends" => spread,
      "globals" => (globals.uniq.sort unless globals.empty?),
      "constant_names" => tokens.select { |t| t.match?(CONSTANT_TEXT) }.uniq,
      "functions" => (functions unless functions.empty?), "registered" => (registered unless registered.empty?),
      "const_defined" => (true if const_defined),
      "constructors" => (constructors unless constructors.empty?),
      "paths" => paths.uniq.sort, "host_open" => host_open.uniq.sort}.compact]
  end

  def array_writes(text, cxx)
    return [] unless text.include?("sp_cext_array_ptr((VALUE)")
    text = plain_strings(text) if cxx
    ArrayPointers.new(source_only(text).scan(TOKEN), cxx).written
  end

  def write_atomic(path, bytes)
    temp = "#{path}.tmp.#{$$}"
    File.write(temp, bytes)
    File.rename(temp, path)
  ensure
    File.delete(temp) if temp && File.exist?(temp)
  end

  ASSEMBLY = %w[.S .s].freeze
  CXX = %w[.cc .cxx .cpp].freeze
  # The C++ runtime, which an Init in C++ calls for real in the recorder: its containers, exceptions and the language's
  # own support, and not what reads a file, a clock or a random source or starts a thread.
  CXX_RUNTIME = /\A(?:_ZN?K?S[tabsiod]|_ZNK?St|_ZT[VTIS](?:S|N?St|N10__cxxabiv1|[a-zPK]+\z)|_Zn[aw]|_Zd[al]|__cxa_|__gxx_|__dynamic_cast\z|_Unwind_|__dso_handle\z|__once_proxy\z)/
  CXX_WORLD = /filebuf|[io]?fstream|random_device|chrono|filesystem|thread/
  # Ruby's C API and the bridge's: an assembly source calling these would hide the call from the scanner.
  RUBY_API = /\A(?:rb_|ruby_|sp_|onig)/

  def assembly?(path)
    ASSEMBLY.include?(File.extname(path))
  end

  def cxx?(path)
    CXX.include?(File.extname(path))
  end

  def source?(path)
    File.file?(path) && (File.extname(path) == '.c' || cxx?(path) || assembly?(path))
  end

  # The C++ compiler that comes with a C compiler: g++-13 of gcc-13, zig c++ of zig cc. CXX names another.
  def cxx_compiler(compiler)
    named = Shellwords.split(ENV.fetch('CXX', ''))
    return named unless named.empty?
    words = compiler.dup
    at = words.length - 1
    at -= 1 while at > 0 && !words[at].match?(/(?:gcc|clang|cc)(?:-[0-9.]+)?(?:\.exe)?\z/)
    words[at] = words[at].sub(/(?:gcc|clang|cc)(?=(?:-[0-9.]+)?(?:\.exe)?\z)/) { |name| {'gcc' => 'g++', 'clang' => 'clang++'}.fetch(name, 'c++') }
    words
  end

  # What compiles a source, up to its -c and -o. C's -std is for a C source alone: the assembler-with-cpp driver
  # rejects it.
  def compile_with(compiler, path, flags, cflags, cxxflags)
    return [*cxx_compiler(compiler), *flags, *(cxxflags || c_std_less(cflags))] if cxx?(path)
    return [*compiler, *flags, *c_std_less(cflags)] if assembly?(path)
    [*compiler, C_STD, *flags, *cflags]
  end

  def c_std_less(flags)
    flags.reject { |flag| flag.start_with?('-std=') }
  end

  # The libraries a program links an extension's objects with: C++ ones need the C++ runtime, which cc does not add.
  def link_libs(sources, libs)
    return libs unless sources.any? { |path| cxx?(path) }
    runtime = RUBY_PLATFORM.match?(/darwin|bsd/) ? '-lc++' : '-lstdc++'
    # (not `|`: a library may stand again after an archive that needs it)
    libs.include?(runtime) ? libs : libs + [runtime]
  end

  # C++'s raw string literals as plain ones, which TOKEN reads
  def plain_strings(text)
    text.gsub(/(?<![A-Za-z0-9_"])(?:u8|[uUL])?R"([^()\\\s]*)\((.*?)\)\1"/m) { '"' + $2.gsub(/["\\]/) { |c| "\\" + c }.gsub("\n", "\\n") + '"' }
  end

  # A mangled name of data: a vtable, type information, a guard, or a name with no parameter list after it
  def mangled_data?(symbol)
    return true if symbol.match?(/\A_Z(?:T[VTIS]|G)/)
    return false unless symbol.start_with?('_ZN')
    rest = symbol[3..]
    while (length = rest[/\A[0-9]+/])
      rest = rest[(length.length + length.to_i)..].to_s
    end
    rest == 'E'
  end

  def mangled_function?(symbol)
    symbol.start_with?('_Z') && !mangled_data?(symbol)
  end

  # A source and its headers by the names mkmf's Makefile compiles them under in their own directory (__FILE__ in
  # an extension's error messages).
  def local_names(source)
    "-fmacro-prefix-map=#{File.dirname(source)}/="
  end

  # The names the headers give an extension of the runtime's extension layer.
  API_NAMES = /\A(?:rb_|ruby_|st_|onig|sp_cext_)/

  # The symbols the runtime's extension layer defines (the sp_cext* members
  # of its archive): what an archived extension object can import of it.
  # With functions, those of functions alone.
  def runtime_symbols(threaded, functions: false)
    archive = File.join(ROOT, "lib", threaded ? "libspinel_cext_rt_mt.a" : "libspinel_cext_rt.a")
    raise Refusal, "#{archive} is missing: build the extension runtime before an extension" unless File.file?(archive)
    darwin = RUBY_PLATFORM.include?("darwin")
    symbols = []
    ours = false
    command("nm", "-g", "-P", archive).lines.each do |line|
      text = line.strip
      # a member's heading: "libx.a[sp_cext.o]:" (GNU), "sp_cext.o:" (LLVM)
      if text.match?(/:\z/)
        ours = text.match?(/(?:\A|[\[(\/])sp_cext[A-Za-z_0-9]*\.o[\])]?:\z/)
        next
      end
      next unless ours
      sym, type, = text.split
      next unless sym && type
      next if type == "U" || type == "w" || type == "v"
      next if functions && type != "T" && type != "W"
      sym = sym.delete_prefix("_") if darwin
      symbols << sym
    end
    symbols.uniq
  end

  # [name, type] of an object's global symbols, a weak import's type a `w`
  # (or `v`), another import's a `U`. nm -P gives a Mach-O object's imports `U`
  # all of them; its -m says which are weak. Darwin's single ABI underscore
  # goes, not the C identifier's own.
  def global_symbols(object)
    darwin = RUBY_PLATFORM.include?("darwin")
    weak = darwin ? command("nm", "-g", "-m", object).scan(/\(undefined\) weak external (\S+)/).map { |found| found[0].to_s } : []
    symbols = []
    command("nm", "-g", "-P", object).lines.each do |line|
      sym, type, = line.split
      next unless sym && type
      type = "w" if type == "U" && weak.include?(sym)
      symbols << [darwin ? sym.delete_prefix("_") : sym, type]
    end
    symbols
  end

  # The global symbols objects define
  def defined_symbols(objects)
    symbols = []
    objects.each do |obj|
      global_symbols(obj).each { |sym, type| symbols << sym unless type == "U" || type == "w" || type == "v" }
    end
    symbols
  end

  # An extension's objects as one, with names of its own. CRuby loads each .so for itself, with all its units: two
  # extensions may define a function of one name, or one the runtime has, and a unit nothing calls (a static
  # constructor that registers it) is there. So the objects are joined, with what they take from static libraries, and
  # each name they define but Init's gets the extension's in front. A linker that joins none leaves separate objects,
  # of which the program takes those that are called.
  def own_objects(compiler, objects, libraries, name, init, output)
    begin
      command(*compiler, "-nostdlib", "-r", *objects, *libraries, "-o", output)
      objects = [output]
    rescue Refusal => e
      warn "spinel cext: #{name}: units that no other one calls are left out: #{e.message.lines.first.to_s.strip}"
    end
    renames = {}
    defined_symbols(objects).each { |sym| renames[sym] = "#{name}_own_#{sym}" unless sym == init }
    # (mingw's .refptr.x, the address of x, stays one of all extensions where x is no own name)
    renames.reject! { |sym, _| sym.start_with?(".refptr.") && !renames.key?(sym.delete_prefix(".refptr.")) }
    objects.each_with_index.map do |object, i|
      own = output.sub(/\.o\z/, "-own#{i}.o")
      rename_symbols(object, own, renames)
      own
    end
  end

  # where the bracket ends whose content starts here
  def closing(tokens, start)
    depth = 0; at = start
    while at < tokens.length
      depth += 1 if ["(", "[", "{"].include?(tokens[at])
      depth -= 1 if [")", "]", "}"].include?(tokens[at])
      return at if depth < 0
      at += 1
    end
    raise Refusal, "scanner: unterminated bracket"
  end

  # The functions a source defines, each with the names it calls.
  def function_calls(tokens)
    calls = {}
    function_bodies(tokens).each do |name, body|
      called = []
      body.each_with_index { |t, i| called << t if body[i + 1] == "(" && t.match?(IDENTIFIER) }
      calls[name] = called.uniq
    end
    calls
  end

  # [method name, function] of the methods a source registers by a literal name
  def registered_functions(tokens)
    found = []
    tokens.each_with_index do |t, i|
      next unless DEFINERS.include?(t) && tokens[i + 1] == "("
      args, = arguments(tokens, i + 2)
      next unless args.length == 4 && args[1].all? { |word| word.start_with?('"') }
      function = args[2].grep(IDENTIFIER).last
      found << [c_string(args[1], t), function] if function
    end
    found
  end

  # The methods whose C function defines methods itself, when the program calls it.
  def late_names(functions, registered)
    callers = {}
    functions.each { |name, called| called.each { |callee| (callers[callee] ||= []) << name } }
    reaching = {}
    pending = DEFINERS.dup
    until pending.empty?
      callers.fetch(pending.shift, []).each do |name|
        next if reaching[name]
        reaching[name] = true
        pending << name
      end
    end
    registered.select { |_, function| reaching[function] }.map(&:first).uniq.sort
  end

  # What Init defines, and the methods the extension defines later on: the recorder ran each method of late_names, and
  # what one of them defined follows the line that names it. The classes and modules it made are declared as Init's
  # are. A method the program finds only from then on has a def of its own that runs at that moment (render). One
  # that did more than define classes and methods is left out, and refused where it runs.
  def late_definitions(events, names)
    definitions = []; runs = []
    events.each do |event|
      if event["kind"] == "late" then runs << []
      elsif runs.empty? then definitions << event
      else runs.last << event
      end
    end
    methods = []
    slot = definitions.count { |d| %w[method allocator].include?(d["kind"]) }
    known = definitions.select { |d| d["kind"] == "method" }.map { |d| d.values_at("owner", "name", "scope") }
    runs.each do |run|
      made = run.select { |d| d["kind"] == "method" }
      next if made.empty?
      next unless run.all? do |d|
        %w[class module method].include?(d["kind"]) ||
        (d["kind"] == "undef_method" && made.any? { |m| m["owner"] == d["owner"] && m["name"] == d["name"] })
      end
      run.each do |d|
        next unless %w[class module].include?(d["kind"])
        definitions << d unless definitions.any? { |o| o["path"] == d["path"] }
      end
      made.each do |d|
        # a module function is a method of the module; one of Object is a function every object has
        other = made.any? { |m| m["owner"] == d["owner"] && m["name"] == d["name"] && m["scope"] != d["scope"] }
        next if other && d["scope"] == (d["owner"] == "Object" ? "singleton" : "instance")
        key = d.values_at("owner", "name", "scope")
        next if known.include?(key)
        known << key
        methods << d.merge("function" => slot)
        slot += 1
      end
    end
    # (a private one, a module function's instance method, is called without a receiver)
    called = definitions.select { |d| d["kind"] == "method" && names.include?(d["name"]) }.map do |d|
      "#{"private " if d["visibility"] == "private"}#{d["owner"]}#{d["scope"] == "singleton" ? "." : "#"}#{d["name"]}"
    end
    [definitions, methods.empty? ? nil : {"calls" => called.uniq, "methods" => methods}]
  end

  # What the functions of lib/sp_cext_api.c send: that file implements the
  # part of the API that calls Ruby's own methods, by CALL0(value, "name")
  # to CALL3, CALLV with an argument vector, their B forms with a block, and
  # RUBY0("r.code") to RUBY3 for code of the receiver r and the arguments
  # a0 to a2. An extension that uses such a function needs the stubs, and
  # those of the functions it calls in turn.
  def api_functions
    functions = runtime_functions("lib/sp_cext_api.c")
    # the API's other files send nothing by those macros, but call such
    # functions: rb_integer_pack takes a Float by rb_to_int
    API_CALLERS.each do |file|
      bodies = runtime_functions(file)
      bodies.each do |name, tokens|
        next if functions.key?(name)
        functions[name] = tokens.select { |token| functions.key?(token) || bodies.key?(token) }
      end
    end
    functions
  end

  API_CALLERS = %w[lib/sp_cext_bridge.c lib/sp_cext_io.c]
  def runtime_functions(file)
    path = File.join(ROOT, file)
    raise Refusal, "#{path} is missing" unless File.file?(path)
    function_bodies(File.read(path).gsub(%r{/\*.*?\*/}m, " ").gsub(/^#.*?(?<!\\)$/m, " ").scan(TOKEN))
  end

  def function_bodies(tokens)
    functions = {}
    at = 0
    while at < tokens.length
      if tokens[at + 1] == "(" && tokens[at].match?(IDENTIFIER)
        # `VALUE (rb_inspect)(VALUE v) {` names a function that is a macro as well
        at += 2 if tokens[at + 3] == ")" && tokens[at + 4] == "("
        name = tokens[at]
        start = tokens[at + 1] == ")" ? at + 3 : at + 2
        close = closing(tokens, start)
        if tokens[close + 1] == "{"
          last = closing(tokens, close + 2)
          functions[name] = tokens[close + 2...last]
          at = last
        else
          at = close
        end
      end
      at += 1
    end
    functions
  end

  # The builtin modules whose class methods C reaches by their names (rb_path2class("Marshal"))
  NAMED_MODULE = /"(Dir|Encoding|File|GC|IO|Kernel|Marshal|Math|ObjectSpace|Process|Random|Regexp|Signal|Thread|Time|Warning)"/

  # [sends, snippets, the class variables and modules a send goes to] of the API functions an object imports
  def api_sends(symbols)
    @api_functions ||= api_functions
    sends = []; snippets = []; classes = []
    # the scan of the source knows what those of a fixed name are called with
    pending = symbols.select { |name| @api_functions.key?(name) && !NAMED_SENDS.key?(name) }
    seen = pending.dup
    until pending.empty?
      tokens = @api_functions[pending.shift]
      classes.concat(tokens.filter_map { |token| token[NAMED_MODULE, 1] })
      tokens.each_with_index do |t, i|
        if @api_functions.key?(t) && !seen.include?(t) && !SENDS.key?(t)
          seen << t
          pending << t
        end
        next unless tokens[i + 1] == "(" && (form = t[/\ACALL([0-9]|V)[BK]?\z/, 1] || t[/\ARUBY([0-9])\z/, 1])
        args, = arguments(tokens, i + 2)
        if t.start_with?("RUBY")
          snippets << [c_string(args[0], t), form.to_i]
        elsif args[1].all? { |word| word.start_with?('"') }
          # (rb_cThread makes the program a threaded one, as naming Thread does: rb_thread_create)
          classes << args[0][0] if args[0].size == 1 && args[0][0].match?(/\Arb_[cm][A-Z]/)
          sends << [c_string(args[1], t), (form == "V" ? "*" : form) + (t.end_with?("B") ? "&" : t.end_with?("K") ? "k" : "")]
        end
      end
    end
    [sends.uniq.sort, snippets.uniq.sort, classes.uniq]
  end

  # What the archived object is compiled with: the inline accessors too,
  # unless the runtime is one without direct values (SP_CEXT_NO_DIRECT, a
  # 32-bit or big-endian target), which defines no layout symbol for them.
  def ship_defines(runtime)
    return [*RECORD_DEFINES, "-DSP_CEXT_INLINE"] if runtime.any? { |sym| sym.match?(DIRECT_ABI) }
    RECORD_DEFINES
  end

  def validate_flags(flags)
    safe = /\A(?:-(?:I|D|U).+|-std=(?:c|gnu)(?:89|90|9x|99|1x|11|17|18|2x|23)|-std=(?:c|gnu)\+\+(?:98|03|0x|11|1y|14|1z|17|2a|20|2b|23)|-stdlib=lib(?:std)?c\+\+|-O(?:[0-3sg]|fast)?|-m(?:arch|tune|cpu|fpu|float-abi)=[A-Za-z0-9_.+-]+|-m(?:no-)?(?:sse|sse2|sse3|ssse3|sse4|sse4\.1|sse4\.2|avx|avx2|aes|pclmul|popcnt|bmi|bmi2|f16c|fma|crc32|sha|neon|mmx|lzcnt)|-m64|-g(?:gdb)?[0-3]?|-pipe|-pthread|-pedantic|-f(?:PIC|pic|no-common|no-fast-math|declspec|stack-protector-strong|stack-clash-protection|cf-protection(?:=(?:full|branch|return|none))?|(?:file|debug|macro)-prefix-map=.+|(?:no-)?strict-aliasing|(?:no-)?strict-overflow|wrapv|(?:no-)?omit-frame-pointer|(?:no-)?unroll-loops|(?:no-)?inline-functions|inline-limit=[0-9]+|(?:no-)?tree-vectorize|(?:no-)?stack-protector|no-plt|no-semantic-interposition|(?:un)?signed-char|exceptions|(?:no-)?asynchronous-unwind-tables|(?:function|data)-sections|diagnostics-[A-Za-z0-9_=-]+|gnu89-inline|visibility=(?:hidden|default)|visibility-inlines-hidden|no-exceptions|(?:no-)?rtti|(?:no-)?threadsafe-statics|permissive)|-W[A-Za-z0-9_=,.-]+)\z/
    unknown = flags.reject { |flag| flag.match?(safe) }
    raise Refusal, "unsupported C extension compiler flag #{unknown.first}" unless unknown.empty?
    flags
  end

  # Links a program that names the functions: the libraries define them, or this refuses.
  def link_native(compiler, dir, symbols, links)
    probe = File.join(dir, "import-probe.c")
    declarations = symbols.map { |symbol| "extern void #{symbol}(void);" }.join("\n")
    File.write(probe, declarations + "\nvoid (*volatile imports[])(void)={" + symbols.join(",") + "};\nint main(void){return imports[0]==0;}\n")
    command(*compiler, probe, *links, "-o", File.join(dir, "import-probe"))
  end

  # Those of the weak imports that no library defines (zstd's trace hooks): the program links without them, and the
  # extension finds their address 0.
  def absent(compiler, dir, weak, links)
    weak.select do |symbol|
      link_native(compiler, dir, [symbol], links)
      false
    rescue Refusal
      true
    end
  end

  # What a link says of them: ELF's nothing. Mach-O's refuses an import that no
  # library defines, a weak one too, unless it is named.
  def absent_flags(symbols)
    RUBY_PLATFORM.include?("darwin") ? symbols.map { |symbol| "-Wl,-U,_#{symbol}" } : []
  end

  # Renames symbols in a copy of an object, defined ones and imports, by appending the new names to its string table.
  # Code, data and relocations stay as compiled: they name a symbol by its number.
  def rename_symbols(input, output, renames)
    bytes=File.binread(input)
    if bytes.byteslice(0,4)=="\xcf\xfa\xed\xfe".b
      offset=32; symtab=nil
      bytes.byteslice(16,4).unpack1('V').times do
        kind,size=bytes.byteslice(offset,8).unpack('V2')
        symtab=offset if kind==2
        offset+=size
      end
      raise Refusal,'object has no symbol table' unless symtab
      symbols,count,strings,length=bytes.byteslice(symtab+8,16).unpack('V4')
      names=bytes.byteslice(strings,length); placed={}
      count.times do |index|
        entry=symbols+index*16
        name=string_at(names,bytes.byteslice(entry,4).unpack1('V'))
        replacement=renames[name.delete_prefix('_')]
        bytes[entry,4]=[place_string(names,placed,'_'+replacement)].pack('V') if replacement
      end
      bytes[symtab+16,8]=[bytes.bytesize,names.bytesize].pack('V2')
      bytes << names
    elsif bytes.byteslice(0,4)=="\x7fELF".b
      wide=bytes.getbyte(4)==2; little=bytes.getbyte(5)==1
      half=little ? 'v' : 'n'; long=little ? 'V' : 'N'
      word=wide ? (little ? 'Q<' : 'Q>') : long
      width=wide ? 8 : 4
      # where the section headers' place, size and number stand, and in one its offset, size, link and entry size
      at_sections,at_size,at_count=wide ? [40,58,60] : [32,46,48]
      at_offset,at_length,at_link,at_stride=wide ? [24,32,40,56] : [16,20,24,36]
      sections=bytes.byteslice(at_sections,width).unpack1(word)
      size=bytes.byteslice(at_size,2).unpack1(half)
      count=bytes.byteslice(at_count,2).unpack1(half)
      # (a count that does not fit is the size of the first section, which is none)
      count=bytes.byteslice(sections+at_length,width).unpack1(word) if count==0
      count.times do |index|
        section=sections+index*size
        next unless bytes.byteslice(section+4,4).unpack1(long)==2
        strings_section=sections+bytes.byteslice(section+at_link,4).unpack1(long)*size
        strings=bytes.byteslice(strings_section+at_offset,width).unpack1(word)
        names=bytes.byteslice(strings,bytes.byteslice(strings_section+at_length,width).unpack1(word)); placed={}
        symbols=bytes.byteslice(section+at_offset,width).unpack1(word)
        stride=bytes.byteslice(section+at_stride,width).unpack1(word)
        (bytes.byteslice(section+at_length,width).unpack1(word)/stride).times do |slot|
          entry=symbols+slot*stride
          replacement=renames[string_at(names,bytes.byteslice(entry,4).unpack1(long))]
          bytes[entry,4]=[place_string(names,placed,replacement)].pack(long) if replacement
        end
        bytes[strings_section+at_offset,width]=[bytes.bytesize].pack(word)
        bytes[strings_section+at_length,width]=[names.bytesize].pack(word)
        bytes << names
      end
    elsif bytes.byteslice(0,2)=="\x64\x86".b
      # x86-64 COFF (mingw-w64): 18-byte symbols, the string table right
      # after them, its first word its size. A name longer than 8 bytes is a
      # zero word then its string table offset. A weak external (class 105,
      # which nm lists as `w`) is renamed as every symbol, so a weak import
      # reaches the trap too rather than resolving to 0.
      symbols,count=bytes.byteslice(8,8).unpack('V2')
      strings=symbols+count*18
      length=bytes.byteslice(strings,4).unpack1('V')
      raise Refusal,'object has data after its string table' unless strings+length==bytes.bytesize
      names=bytes.byteslice(strings,length); placed={}
      index=0
      while index<count
        entry=symbols+index*18
        raw=bytes.byteslice(entry,8)
        far=raw.byteslice(0,4)=="\0\0\0\0".b
        name=far ? string_at(names,raw.byteslice(4,4).unpack1('V')) : raw.split("\0",2).first
        replacement=renames[name]
        bytes[entry,8]=[0,place_string(names,placed,replacement)].pack('V2') if replacement
        index+=1+bytes.getbyte(entry+17)
      end
      names[0,4]=[names.bytesize].pack('V')
      bytes[strings,length]=names
    else
      raise Refusal,'renaming symbols requires an ELF, Mach-O64 or x86-64 COFF object'
    end
    File.binwrite(output,bytes)
  end

  def string_at(names, position)
    names.byteslice(position, names.index("\0", position) - position)
  end

  # Where a name stands in the string table, put at its end the first time
  def place_string(names, placed, name)
    placed[name] ||= begin
      position = names.bytesize
      names << name << "\0"
      position
    end
  end

  def callable_symbols(tokens)
    names = []
    tokens.each_with_index do |token, index|
      names << token if tokens[index + 1] == '(' && token.match?(/\A[A-Za-z_][A-Za-z_0-9]*\z/)
      # glibc redirects some function declarations with an assembler name,
      # e.g. strerror_r(...) __asm__("" "__xpg_strerror_r"). A data
      # declaration, including a function pointer, has no function name
      # immediately before the balanced argument list.
      next unless %w[__asm__ __asm asm].include?(token) && tokens[index - 1] == ')'
      position = index - 2
      depth = 1
      while position >= 0 && depth > 0
        depth += 1 if tokens[position] == ')'
        depth -= 1 if tokens[position] == '('
        position -= 1
      end
      function = position >= 0 ? tokens[position] : ''
      next unless depth == 0 && names.include?(function) && !%w[__attribute__ __attribute].include?(function)
      next unless tokens[index + 1] == '('
      position = index + 2
      symbol = ''
      while position < tokens.length && tokens[position].match?(/\A"[A-Za-z_0-9]*"\z/)
        symbol += tokens[position][1...-1]
        position += 1
      end
      next unless tokens[position] == ')' && symbol.match?(/\A[A-Za-z_][A-Za-z_0-9]*\z/)
      symbol = symbol.delete_prefix('_') if RUBY_PLATFORM.include?('darwin')
      names << symbol
    end
    names
  end

  # Those of the names that the preprocessed sources declare or call as functions. Only the declarations with one
  # of the names are split into tokens: the system headers of 60 sources are 100 MB.
  def callable_names(paths, names)
    names |= names.filter_map { |name| name[FORTIFIED, 1] }
    found = []
    paths.each do |path|
      left = names - found
      break if left.empty?
      word = /(?<![A-Za-z_0-9])(?:#{left.join("|")})(?![A-Za-z_0-9])/
      declaration = +""
      File.binread(path).each_line do |line|
        next if line.start_with?("#")
        declaration << line
        next unless line.match?(/[;{}]/)
        found |= callable_symbols(declaration.scan(TOKEN)) if declaration.match?(word)
        declaration = +""
      end
    end
    found
  end
  # a fortified call, __strncat_chk for strncat, stands in no source
  FORTIFIED = /\A__(\w+)_chk\z/

  # kept: the objects of an extension that is recorded more than once, plain and threaded, by what was compiled
  def record(name:, init:, sources:, output:, declarations: nil, object_archive: nil, cflags: [], cxxflags: nil, cc: ENV.fetch("CC", "cc"), threaded: false, libs: nil, init_imports: [], kept: {})
    raise Refusal, "invalid extension name" unless name =~ /\A[A-Za-z_][A-Za-z_0-9]*\z/
    raise Refusal, "invalid Init symbol" unless init =~ /\AInit_[A-Za-z_0-9]+\z/
    raise Refusal, "at least one C source is required" if sources.empty?
    paths = [output, declarations, object_archive].compact.map { |p| File.expand_path(p) }
    raise Refusal, "artifacts need distinct output paths" unless paths.uniq.length == paths.length
    compiler = Shellwords.split(cc)
    raise Refusal, "empty C compiler command" if compiler.empty?
    # Instrumentation/LTO obscure the import check; build the recorder from
    # ordinary objects. User flags cannot replace its header or compiler action.
    validate_flags(cflags + (cxxflags || []))
    cxx = sources.any? { |source| cxx?(source) }
    raise Refusal,'invalid native initializer import' unless init_imports.all? { |symbol| symbol.match?(/\A[A-Za-z_][A-Za-z_0-9]*\z/) }
    raise Refusal,'native initializer imports require explicit libraries' if !init_imports.empty? && (libs.nil? || libs.empty?)
    Dir.mktmpdir("spinel-cext-record-") do |dir|
      runtime = runtime_symbols(threaded)
      flags = ["-O2", *RECORD_DEFINES, "-I#{ROOT}/include"]
      ship = ["-O2", *ship_defines(runtime), "-I#{ROOT}/include"]
      if threaded
        flags += ["-DSP_THREADS", "-ftls-model=initial-exec"]
        ship += ["-DSP_THREADS", "-ftls-model=initial-exec"]
      end
      # objects: what the recorder links and runs; shipped: what the archive keeps
      objects = []; shipped = []; names = []; arities = []; ivars = []; evals = []; constant_reads = false; computed_ids = false; spread_sends = false; ivar_ids = false; ivar_defined = false; const_defined = false; constructors = []; globals = []; constant_names = []; modules = []; uses = Sends.new
      functions = {}; registered = []
      sources = sources.map { |source| File.expand_path(source) }
      sources.each { |source| raise Refusal, "missing C source #{source}" unless File.file?(source) }
      # Both compiles are scanned: a source may read differently under
      # either define, and what the program links is the second one.
      passes = [["recorded", flags], ["extension", ship]]
      preprocessed = ->(pass, i) { File.join(dir, "#{pass}#{i}.i") }
      scanned = sources.each_index.reject { |i| assembly?(sources[i]) }
      commands(scanned.flat_map { |i| passes.map { |pass, use| [*compile_with(compiler, sources[i], use, cflags, cxxflags), local_names(sources[i]), "-E", sources[i], "-o", preprocessed.call(pass, i)] } }, dir)
      # (for all sources at once: rb_ary_entry must see in each what one of them wrote)
      writes = scanned.flat_map { |i| array_writes(File.read(preprocessed.call("extension", i)), cxx?(sources[i])) }.uniq.sort
      ship << "-DSP_CEXT_ARRAY_WRITES(line)=(#{writes.map { |line| "(line)==#{line}" }.join("||")})" unless writes.empty?
      compiles = []; made = []
      paths = []; host_open = []
      sources.each_with_index do |source, i|
        if assembly?(source)
          # Not scanned: machine code names no Ruby method, and nm below refuses one that calls Ruby's C API.
          obj = File.join(dir, "extension#{i}.o")
          command(*compile_with(compiler, source, flags, cflags, cxxflags), "-c", source, "-o", obj)
          called = command("nm", "-u", "-P", obj).lines.map { |line| line.split.first.to_s }
          called = called.map { |sym| sym.delete_prefix("_") } if RUBY_PLATFORM.include?("darwin")
          ruby = called.grep(RUBY_API)
          raise Refusal, "#{File.basename(source)}: assembly calling #{ruby.sort.join(', ')} is outside the recorder subset" unless ruby.empty?
          objects << obj
          shipped << obj
          next
        end
        passes.each do |pass, use|
          text = File.read(preprocessed.call(pass, i))
          if cxx?(source)
            text = plain_strings(text)
            File.write(preprocessed.call(pass, i), text)
          end
          ids, argc, bridge = scan(text, uses)
          modules |= source_only(text).scan(NAMED_MODULE).flatten if pass == "extension"
          names.concat(ids); arities.concat(argc)
          ivars.concat(bridge["ivars"]); evals.concat(bridge["evals"])
          constant_reads ||= bridge["constant_reads"]
          computed_ids ||= bridge["computed_ids"]
          ivar_ids ||= bridge["ivar_ids"]
          ivar_defined ||= bridge["ivar_defined"]
          const_defined ||= bridge["const_defined"]
          constructors.concat(bridge.fetch("constructors", []))
          globals.concat(bridge.fetch("globals", []))
          constant_names |= bridge["constant_names"]
          bridge.fetch("functions", {}).each { |function, called| functions[function] = functions.fetch(function, []) | called }
          registered |= bridge.fetch("registered", [])
          spread_sends ||= bridge["spread_sends"]
          paths.concat(bridge["paths"]); host_open.concat(bridge["host_open"])
          obj = File.join(dir, "#{pass}#{i}.o")
          (pass == "recorded" ? objects : shipped) << obj
          # The threaded compile is another one only for a source that tests
          # SP_THREADS or has a thread-local variable (its -ftls-model).
          text << "\0threaded" if threaded && text.match?(/__thread|_Thread_local/)
          text << "\0writes #{writes.join(" ")}" if !writes.empty? && pass == "extension"
          key = [source, pass, Digest::SHA256.hexdigest(text)]
          if kept.key?(key)
            File.binwrite(obj, kept[key])
          else
            compiles << [*compile_with(compiler, source, use, cflags, cxxflags), local_names(source), "-c", source, "-o", obj]
            made << [key, obj]
          end
        end
      end
      commands(compiles, dir)
      made.each { |key, obj| kept[key] = File.binread(obj) }
      texts = scanned.flat_map { |i| passes.map { |pass, _| preprocessed.call(pass, i) } }
      rec = File.join(dir, "recorder.o")
      command(*compiler, C_STD, *flags, *cflags, "-I#{ROOT}/tools/cext", "-c", "#{ROOT}/tools/cext/recorder.c", "-o", rec)
      # Cross-TU helpers are definitions of this extension, not imports.
      defined = []; undefined = []; required = []; api = []; own = []
      [rec, *objects].each do |obj|
        global_symbols(obj).each do |sym, type|
          if type == "U" || type == "w" || type == "v"
            undefined << sym unless obj == rec
            required << sym if type == "U"
          else
            defined << sym
            api << sym if obj == rec
            own << sym unless obj == rec
          end
        end
      end
      # (the GOT is the linker's: PIE code names it for a global another unit defines)
      unknown = (undefined.uniq - defined - LIBC - %w[_GLOBAL_OFFSET_TABLE_]).grep_v(OUTLINE_ATOMICS)
      imports=[]; gone=[]; record_objects=objects
      links=libs.to_a.map { |lib| lib.start_with?('-') || File.file?(lib) ? lib : '-l'+lib }
      # A function of the API that the recorder has no answer for: Init may
      # not call it, and the methods it defines may.
      denied = unknown.grep(API_NAMES) & runtime_symbols(threaded, functions: true)
      unless denied.empty?
        File.write(File.join(dir, "denied.c"), "#include \"recorder.h\"\n" + denied.map { |sym| "void #{sym}(void) { sp_cext_record_denied(\"#{sym}\"); }" }.join("\n") + "\n")
        imports << File.join(dir, "denied.o")
        command(*compiler, "-I#{ROOT}/tools/cext", "-c", File.join(dir, "denied.c"), "-o", imports[0])
        unknown -= denied
      end
      unless unknown.empty?
        raise Refusal, "#{unknown.sort.join(', ')}: external API is outside the deterministic recorder subset" if libs.nil?
        callable=callable_names(texts,unknown-LIBC_DATA)
        invalid=(unknown-callable-LIBC_DATA).reject { |sym| callable.include?(sym[FORTIFIED, 1].to_s) || (cxx && (sym.match?(CXX_RUNTIME) || mangled_function?(sym))) }
        raise Refusal,"#{invalid.sort.join(', ')}: imported native data is outside the recorder subset" unless invalid.empty?
        gone=absent(compiler,dir,unknown-required,links)
        unknown-=gone
        link_native(compiler,dir,unknown,links)
        init_imports|=unknown.grep(LIBRARY_VERSION)|unknown.grep(LIBRARY_INIT) unless libs.empty?
        init_imports|=unknown&LIBC_INIT
        data=unknown&LIBC_DATA
        unknown-=data
        unknown-=unknown.grep(CXX_RUNTIME).select { |sym| mangled_data?(sym) || !sym.match?(CXX_WORLD) } if cxx
        stub=File.join(dir,'imports.c')
        replacements={}
        (unknown-init_imports).each_with_index { |symbol,index| replacements[symbol]="sp_cext_native_import_#{index}" }
        (unknown&LIBC_ANSWERED).each { |symbol| replacements[symbol]="sp_cext_record_#{symbol}" }
        environment=data&%w[environ __environ]
        record_objects=objects.each_with_index.map do |object,index|
          copy=File.join(dir,"record-extension#{index}.o")
          rename_symbols(object,copy,replacements.merge(environment.to_h { |symbol| [symbol,"sp_cext_record_environ"] }));copy
        end
        File.write(stub,"#include \"recorder.h\"\n"+replacements.reject { |symbol,_| LIBC_ANSWERED.include?(symbol) }.map { |symbol,replacement| "void #{replacement}(void){sp_cext_record_external(\"#{symbol}\");}" }.join("\n")+"\nstatic char *none[1];char **sp_cext_record_environ=none;\n")
        object=File.join(dir,'imports.o')
        command(*compiler,'-I'+ROOT+'/tools/cext','-c',stub,'-o',object)
        imports << object
      end
      # The archived objects pass the same check, against the runtime they
      # will be linked with: an import is the extension's own definition, a
      # libc helper, a symbol of the API (one the recorder defines, or one the
      # inline accessors read) that the runtime's extension layer defines, or a
      # native function of the recipe's libraries. Those need not be the ones
      # the recorded objects import: the C compiler may join a sin and a cos
      # into a sincos in one of the two compiles alone.
      ship_defined = []; ship_undefined = []; ship_required = []
      shipped.each do |obj|
        global_symbols(obj).each do |sym, type|
          if type == "U" || type == "w" || type == "v"
            ship_undefined << sym
            ship_required << sym if type == "U"
          else
            ship_defined << sym
          end
        end
      end
      provided = (api + INLINE_IMPORTS + runtime.grep(API_NAMES)).select { |sym| runtime.include?(sym) } + runtime.select { |sym| sym.match?(DIRECT_ABI) }
      foreign = (ship_undefined.uniq - ship_defined - provided - LIBC - %w[_GLOBAL_OFFSET_TABLE_]).grep_v(OUTLINE_ATOMICS) - unknown
      # (what a recorded object imports in vain is gone from `unknown`, so it is asked again here)
      ship_gone = libs.nil? ? [] : absent(compiler, dir, foreign - ship_required, links)
      foreign -= ship_gone
      unless foreign.empty?
        callable = callable_names(texts, foreign - LIBC_DATA)
        refused = libs.nil? ? foreign : foreign.select { |sym| !callable.include?(sym) || sym.match?(RUBY_API) }.reject { |sym| LIBC_DATA.include?(sym) || callable.include?(sym[FORTIFIED, 1].to_s) || (cxx && (sym.match?(CXX_RUNTIME) || mangled_function?(sym))) }
        raise Refusal, "#{refused.sort.join(', ')}: imported by the archived object, which the extension runtime does not provide to it" unless refused.empty?
        link_native(compiler, dir, foreign, links)
      end
      main = File.join(dir, "main.c")
      File.write(main, "#include \"recorder.h\"\nvoid #{init}(void);\nint main(int argc, char **argv) { sp_cext_record_begin(\"#{name}\"); #{init}(); sp_cext_record_late(argc-1, argv+1); sp_cext_record_finish(); return 0; }\n")
      exe = File.join(dir, "record")
      archive = File.join(dir, "libspinel_cext_rec.a")
      command("ar", "rcs", archive, rec)
      # (a source with a main of its own, rdiscount's mktags.c, has it under another name)
      extension = own_objects(compiler, record_objects, [], name, init, File.join(dir, "recorded.o"))
      # (main in C, linked by the C++ driver where a source is C++: that one adds the runtime)
      command(*compiler, C_STD, *flags, *cflags, "-I#{ROOT}/tools/cext", "-c", main, "-o", File.join(dir, "main.o"))
      command(*(cxx ? cxx_compiler(compiler) : compiler), File.join(dir, "main.o"), *extension, *imports, archive,
              *(init_imports.empty? ? [] : links), *absent_flags(gone), "-o", exe)
      # Files keep capture bounded by the child timeout without depending on
      # Open3's streaming API, which the self-hosted project tool does not have.
      out_path = File.join(dir, "events.jsonl")
      err_path = File.join(dir, "events.err")
      late = late_names(functions, registered)
      pid = Process.spawn(exe, *late, pgroup: true, in: File::NULL, out: out_path, err: err_path)
      wait = Thread.new { Process.waitpid2(pid)[1] }
      unless wait.join(10)
        begin
          Process.kill("KILL", -pid)
        rescue Errno::ESRCH
          # The child finished between the timeout and the signal.
        end
        wait.join
        raise Refusal, "#{init}: recorder exceeded 10 seconds"
      end
      status = wait.value
      unless status.success?
        message = File.read(err_path).strip
        message = "#{init}: recorder exited with #{status}" if message.empty?
        raise Refusal, message
      end
      events, late = late_definitions(File.readlines(out_path).map { |line| JSON.parse(line) }, late)
      sends, open_ids, open_sends = uses.table
      arity_names = sends.filter_map { |sent, form| sent if form == "a" }
      if open_sends.include?("a")
        arity_names = computed_ids ? nil : arity_names | open_ids
      end
      sends = sends.reject { |_, form| form == "a" }
      open_sends -= ["a"]
      # (not a function of the API that the extension defines itself, a stand-in for an older Ruby's lack of it)
      imported = (undefined + ship_undefined).uniq - ship_defined
      own_sends, snippets, sent_classes = api_sends(imported)
      snippets = (snippets + globals).uniq.sort
      manifest = {"version" => 1, "extension" => name, "init" => init,
                  "definitions" => events, "literal_ids" => names.uniq.sort,
                  "funcall_arities" => arities.uniq.sort,
                  "sends" => (sends | own_sends).sort, "open_ids" => open_ids, "open_sends" => open_sends,
                  "ivars" => ivars.uniq.sort, "evals" => evals.uniq.sort, "constant_reads" => constant_reads}
      manifest["link_flags"] = absent_flags(ship_gone) unless absent_flags(ship_gone).empty?
      manifest["late"] = late if late
      manifest["object_allocation"] = true if imported.include?("rb_obj_alloc")
      if %w[rb_enumeratorize rb_enumeratorize_with_size rb_frame_this_func].any? { |f| imported.include?(f) }
        manifest["method_names"] = true
        methods = late ? events + late["methods"] : events
        manifest["sends"] = (manifest["sends"] | enumerated(methods, uses.enumerators)).sort
      end
      values = (class_values((imported + sent_classes).uniq) | sent_classes.grep(/\A[A-Z]/) | modules).sort
      manifest["class_values"] = values unless values.empty?
      wraps = %w[rb_data_typed_object_wrap rb_data_typed_object_zalloc rb_data_object_wrap rb_data_object_zalloc]
      manifest["data_classes"] = data_classes(events) if imported.any? { |symbol| wraps.include?(symbol) }
      structs = events.select { _1["kind"] == "struct" }
      unless structs.empty?
        manifest["definitions"] = name_structs(events)
        manifest["literal_ids"] |= ["new", "[]"]
        manifest["funcall_arities"] |= [1, *structs.map { _1["members"].size }]
        manifest["sends"] |= [["[]", "1"], *structs.map { ["new", _1["members"].size.to_s] }]
      end
      manifest["constructors"] = constructors.uniq.sort unless constructors.empty?
      manifest["computed_ids"] = true if computed_ids
      manifest["computed_ivars"] = true if computed_ids && ivar_ids
      manifest["ivar_defined"] = true if ivar_defined
      manifest["const_defined"] = true if const_defined
      manifest["spread_sends"] = true if spread_sends
      manifest["snippets"] = snippets unless snippets.empty?
      manifest["arity_names"] = arity_names.uniq.sort if arity_names && snippets.any? { |code, _| ARITY.value?(code) }
      # an ID made from a table of names reads the constants of those names
      manifest["constant_names"] = constant_names.map { |text| c_string([text]) }.sort if constant_reads && computed_ids && !constant_names.empty?
      # (the Ruby API the extension calls: what its own objects leave undefined, not what the recorder defines)
      manifest["host"] = host_facts(undefined.uniq - own, paths, host_open, computed_ids, constructors)
      ruby = render(manifest)
      if object_archive
        extension_archive = File.join(dir, "extension.a")
        libraries = links.select { |lib| lib.end_with?(".a") && !lib.end_with?(".dll.a") && File.file?(lib) }
        joined = own_objects(compiler, shipped, libraries, name, init, File.join(dir, "extension.o"))
        command("ar", "rcs", extension_archive, *joined)
        write_atomic(object_archive, File.binread(extension_archive))
      end
      write_atomic(declarations, ruby) if declarations
      write_atomic(output, JSON.pretty_generate(manifest) + "\n")
      manifest
    end
  end

  # The manifest's "host" (HOST_CLOSED_API): "closed" where a value the C hands
  # back is one it was handed, made or looked up by a literal name, with the
  # reasons it is open otherwise; the literal constant paths it reads; and
  # "errinfo" where it hands on an exception a callback raised.
  def host_facts(imports, paths, reasons, computed_ids, constructors)
    api = imports.grep(RUBY_API)
    # (a builtin class or module object, rb_cObject, rb_eArgError: data, not a call)
    api = api.grep_v(/\Arb_[cem][A-Z]/)
    open = reasons.dup
    open << "a method ID the extension computed" if computed_ids
    allocates = api.include?("rb_obj_alloc") || api.include?("rb_class_new_instance_kw") || !constructors.empty?
    api.each do |sym|
      next if HOST_CLOSED_API.include?(sym)
      # (by a literal name, recorded in paths; a computed one is in reasons)
      next if %w[rb_const_get rb_const_get_at rb_path2class].include?(sym)
      next if sym == "rb_errinfo"
      # (the class of a value it holds, which opens only where it may also make an instance of that class)
      next if sym == "rb_obj_class" && !allocates
      open << (sym == "rb_obj_class" ? "rb_obj_class beside an allocation" : sym)
    end
    host = {"closed" => open.empty?}
    host["open"] = open.uniq.sort unless open.empty?
    host["paths"] = paths.uniq.sort unless paths.empty?
    host["errinfo"] = true if api.include?("rb_errinfo")
    host
  end

  # The sends of the Enumerators that methods make of themselves: of the methods the function is defined as, and of
  # every one but the constructor for a function that is none (a helper of theirs).
  def enumerated(definitions, enumerators)
    methods = definitions.select { |d| d["kind"] == "method" && d["name"] != "initialize" }
    enumerators.flat_map do |names, form|
      own = names.empty? ? methods : methods.select { |d| names.include?(d["name"]) }
      own.map { |d| [d["name"], d["arity"] < 0 ? form : "#{d["arity"]}&"] }
    end.uniq
  end

  # These internal declarations are artifacts for step 5, not runnable Ruby.
  # String arguments are escaped as Ruby literals; no source text is eval'ed.
  # A Struct takes the name of the first constant Init binds it to, as in CRuby: the declaration moves to that
  # constant's place, under that name, and keeps the generated one as the name the bridge asks for. The send
  # names rb_struct_new and RSTRUCT_GET use are declared with it.
  def name_structs(definitions)
    definitions.select { _1["kind"] == "struct" }.each do |struct|
      anonymous = struct["path"]
      struct["anonymous"] = anonymous
      at = definitions.index { _1["kind"] == "constant" && _1["value"] == {"type" => "reference", "value" => anonymous} }
      next unless at
      constant = definitions[at]
      struct["path"] = constant["owner"] == "Object" ? constant["name"] : "#{constant["owner"]}::#{constant["name"]}"
      struct["constant"] = true
      definitions[at] = struct
      definitions.delete_at(definitions.index { _1.equal?(struct) })
    end
    definitions
  end

  # The stub of a send that hands on a block is another one than the plain
  # send's (src/analyze_cext.c CEXT_BLOCK): few builtins take a block.
  BLOCK = 16
  # An Array of arguments goes to the stub of its length up to this many,
  # and past it to one that spreads it, which no builtin of a fixed number
  # of arguments has (with keywords it is the stub of 0 arguments).
  SPREAD_ARITIES = (0..4)

  def stubs_of(name, form)
    if form.end_with?("k")
      return [[8, name, form.to_i]] unless form.start_with?("*")
      return SPREAD_ARITIES.drop(1).map { |arity| [8, name, arity] } << [8, name, 0]
    end
    block = form.end_with?("&") ? BLOCK : 0
    return [[block, name, form.to_i]] unless form.start_with?("*")
    SPREAD_ARITIES.map { |arity| [block, name, arity] } << [6 + block, name, 1]
  end

  # The code of ARITY for these names alone
  def arity_code(code, names)
    arms = names.map { |name| "when #{name.to_sym.inspect} then #{code.sub("a0", name.to_sym.inspect)}" }
    missing = "raise NotImplementedError, \"a method's arity by a name the C extension's source does not tell\""
    arms.empty? ? missing : ["case a0", *arms, "else #{missing}", "end"].join("\n")
  end

  # The extension's own classes below Object whose allocator Init leaves alone: Ruby allocates their instances, and C may
  # wrap data in one all the same (yajl's Parser).
  def data_classes(events)
    told = events.select { |d| d["kind"] == "allocator" || d["kind"] == "undef_allocator" }.map { |d| d["owner"] }
    names = []
    events.each do |d|
      next unless d["kind"] == "class" && !told.include?(d["path"])
      names << d["path"] if d["superclass"] == "Object" || names.include?(d["superclass"])
    end
    names.uniq
  end

  # The builtin classes and modules (not the exceptions) whose rb_c*/rb_m* variable an object, or an API function it calls,
  # reads: a stub's receiver can be one, whose class methods it then answers (rb_funcall(rb_cRandom, ...)).
  def class_values(symbols)
    rows = File.read("#{ROOT}/include/ruby/spinel_classes.h").scan(/X\((rb_[cm]\w+), "([^"]+)"/)
    rows += %w[String Array Hash Integer Float IO Symbol].map { |name| ["rb_c#{name}", name] } << ["rb_mKernel", "Kernel"]
    rows.select { |symbol, _| symbols.include?(symbol) }.map { |_, name| name }.sort
  end

  # The program's method that a definition outside Init runs (lib/sp_cext_bridge.c define_late)
  def late_def(manifest, definition) = "__late_cext_#{manifest["extension"].gsub(/[^A-Za-z0-9_]/, "_")}_#{definition["function"]}"

  # The first line is the mark by which Fluxpinel knows the file (fluxpinel/src/load.c).
  # `# spinel: defer-refusals`: a stub of a method the compiler has no code
  # for raises where C calls it, and the program builds.
  # A file that Init requires last comes after the definitions, as it may replace methods the C defined; every other one
  # comes before Init, which may read what the file defines.
  def render(manifest)
    definitions = manifest["definitions"]
    last = definitions.reverse.take_while { |d| d["kind"] == "require" }.reverse
    first = definitions.first(definitions.size - last.size).select { |d| d["kind"] == "require" }
    # (the host's facts, host_facts, ride the extension's own declaration: a line of their own would be a
    # statement of the program)
    host = manifest.fetch("host", {})
    facts = host.empty? ? "" : ", #{!!host['closed']}, #{!!host['errinfo']}" + host.fetch("paths", []).map { ", #{_1.dump}" }.join
    lines = ["# Generated C extension declarations (compiler bridge required).",
             "# spinel: defer-refusals",
             *first.map { |d| "require #{d['name'].dump}" },
             "__cext_extension(#{manifest['extension'].dump}, #{manifest['init'].dump}, 1#{facts})"]
    definitions.each do |d|
      next if d["kind"] == "require"
      args = case d["kind"]
             when "class" then [d["path"], d["superclass"]]
             when "module" then [d["path"]]
             when "struct" then [d["path"], d["anonymous"], !!d["constant"], *d["members"]]
             when "reference" then [d["path"]]
             when "method" then d.values_at("owner", "name", "scope", "visibility", "arity", "function")
             when "allocator" then d.values_at("owner", "function")
             when "alias", "singleton_alias" then d.values_at("owner", "name", "original")
             when "attribute", "singleton_attribute" then d.values_at("owner", "name", "read", "write")
             when "include", "extend", "prepend" then d.values_at("owner", "module")
             when "undef_method", "singleton_undef_method" then d.values_at("owner", "name")
             when "undef_allocator" then [d["owner"]]
             when "constant"
               v = d.fetch("value")
               [d["owner"], d["name"], v["type"], v["type"] == "string" ? v["hex"] : v["value"], v["object"], v["frozen"]]
             else raise Refusal, "unknown manifest definition #{d['kind']}"
             end
      literal = args.map { |a| a.is_a?(String) ? a.dump : a.inspect }.join(", ")
      lines << "__cext_#{d['kind']}(#{literal})"
    end
    if (texts = manifest["constant_names"])
      lines << "__cext_constant_names(#{texts.map(&:dump).join(", ")})"
    end
    late = manifest["late"]
    if late
      lines << "__cext_late(#{late["calls"].map(&:dump).join(", ")})"
      late["methods"].each do |d|
        # (the owner's name is a path from Object, whatever the program names there)
        lines << "def #{late_def(manifest, d)}" << "::#{d["owner"]}.module_eval do" <<
          "__cext_late_method(#{d.values_at("owner", "name", "scope", "visibility", "arity", "function").map(&:inspect).join(", ")})" <<
          "end" << "end"
      end
    end
    last.each { |d| lines << "require #{d['name'].dump}" }
    manifest["literal_ids"].each { |id| lines << "__cext_literal_id(#{id.dump})" }
    manifest["funcall_arities"].each { |arity| lines << "__cext_funcall_arity(#{arity})" }
    manifest.fetch("ivars", []).each { |ivar| lines << "__cext_ivar(#{ivar.dump})" }
    manifest.fetch("evals", []).each { |code| lines << "__cext_eval(#{code.dump})" }
    lines << "__cext_constant_reads()" if manifest["constant_reads"]
    lines << "__cext_method_names()" if manifest["method_names"]
    manifest.fetch("data_classes", []).each { |name| lines << "__cext_data_class(#{name.dump})" }
    manifest.fetch("class_values", []).each { |name| lines << "__cext_class_value(#{name.dump})" }
    stubs = manifest["sends"].flat_map { |name, form| stubs_of(name, form) }
    # an ID the scan cannot follow is any of the names left open, with any of the calls' forms
    manifest["open_ids"].each do |name|
      next if name.start_with?("@") || name.match?(HIDDEN_IVAR)
      manifest["open_sends"].each { |form| stubs.concat(stubs_of(name, form)) }
    end
    if manifest["constant_reads"]
      manifest["literal_ids"].each { |name| stubs << [3, name, 0] if name.match?(/\A[A-Z][A-Za-z_0-9]*\z/) }
      stubs << [13, "", 0] if manifest["computed_ids"]
    end
    # Keep the class-value allocation path reachable even for a class only C builds.
    stubs << [9, "allocate", 0] if manifest["object_allocation"]
    manifest.fetch("ivars", []).each { |name| stubs << [1, name, 0] << [2, name, 1] }
    stubs << [11, "", 0] << [12, "", 1] if manifest["computed_ivars"]
    stubs << [14, "", 0] if manifest["ivar_defined"]
    stubs << [15, "", 1] if manifest["const_defined"]
    manifest.fetch("evals", []).each { |code| stubs << [4, code, 0] }
    manifest.fetch("constructors", []).each do |arity|
      stubs << [8, "new", arity] if arity.positive?
      stubs << [0, "new", arity]
    end
    if manifest["computed_ids"]
      (manifest["open_sends"] | ["0", "1"]).each do |form|
        next if form.end_with?("k")   # (no stub takes a computed name and keywords)
        kind = form.start_with?("*") ? 7 : 5
        stubs << [kind + (form.end_with?("&") ? BLOCK : 0), "", kind == 7 ? 1 : form.to_i]
      end
    end
    manifest.fetch("snippets", []).each do |code, arity|
      stubs << [10, code, arity, *(arity_code(code, manifest["arity_names"]) if manifest["arity_names"] && ARITY.value?(code))]
    end
    late["methods"].each { |d| stubs << [10, late_def(manifest, d), 0] } if late
    stubs.uniq.each { |kind, name, arity, code| lines << "__cext_stub(#{kind}, #{name.dump}, #{arity}#{", " + code.dump if code})" }
    lines.join("\n") + "\n"
  end

  def main(args)
    options = {sources: [], cflags: []}
    until args.empty?
      arg = args.shift
      key = {"--name" => :name, "--init" => :init, "--output" => :output, "--cc" => :cc, "--declarations" => :declarations, "--object-archive" => :object_archive, "--cflag" => :cflags}[arg]
      if key
        value = args.shift or raise Refusal, "#{arg} requires a value"
        key == :cflags ? options[key] << value : options[key] = value
      elsif arg.start_with?("-")
        raise Refusal, "unknown option #{arg}"
      else
        options[:sources] << arg
      end
    end
    raise Refusal, "usage: ruby tools/cext-record.rb --name X --init Init_X --output manifest.json [--cflag -Ipath] source.c..." unless [:name, :init, :output].all? { |k| options[k] }
    record(**options)
  rescue Refusal, SystemCallError, JSON::ParserError => e
    warn "spinel cext: #{options[:name]}: #{e.message}"
    2
  else
    0
  end
end
exit CextRecord.main(ARGV) if $PROGRAM_NAME == __FILE__
