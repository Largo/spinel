#!/usr/bin/env ruby
# frozen_string_literal: true
# Generates the conversion tables of lib/sp_transcode.c from the ruby that
# runs this script: every table is read off CRuby's own transcoders by
# enumeration, so what spinel converts is what that ruby converts.
#
#   ruby tools/gen_transcode_tables.rb            # writes lib/sp_transcode_sb.h, _mb_*.h and _mac.h
#   SP_TC_CACHE=dir ruby tools/gen_transcode_tables.rb   # keeps the enumeration in dir (it takes minutes)
#
# Two enumerations per encoding E:
#   decode  every byte sequence E's transcoder to UTF-8 reads as one
#           character, as undefined, or as invalid (the automaton, with what
#           it reads again)
#   encode  every Unicode scalar value the transcoder from UTF-8 writes
# The two are not each other's inverse in CRuby, so both are kept.
#
# Run it with the CRuby the project compares against (lib/sp_encoding_list.h
# names the version).
require "fileutils"

ROOT = File.expand_path("..", __dir__)
CACHE = ENV["SP_TC_CACHE"]

SINGLE = %w[
  ISO-8859-1 ISO-8859-2 ISO-8859-3 ISO-8859-4 ISO-8859-5 ISO-8859-6 ISO-8859-7 ISO-8859-8
  ISO-8859-9 ISO-8859-10 ISO-8859-11 ISO-8859-13 ISO-8859-14 ISO-8859-15 ISO-8859-16
  Windows-1250 Windows-1251 Windows-1252 Windows-1253 Windows-1254 Windows-1255 Windows-1256 Windows-1257
  Windows-874 TIS-620 KOI8-R KOI8-U
  IBM437 IBM720 IBM737 IBM775 CP850 IBM852 CP852 IBM855 CP855 IBM857 IBM860 IBM861 IBM862 IBM863 IBM864
  IBM865 IBM866 IBM869 IBM037
  macCroatian macCyrillic macGreek macIceland macRoman macRomania macTurkish macUkraine
].freeze

# the multi-byte tables, by the group that links together
MULTI = {
  "ja" => %w[EUC-JP Shift_JIS Windows-31J eucJP-ms CP51932 EUC-JIS-2004],
  "ko" => %w[EUC-KR CP949],
  "zh_cn" => %w[GB2312 GB12345 GBK GB18030],
  "zh_tw" => %w[Big5 Big5-HKSCS Big5-UAO CP950 CP951],
}.freeze

U_INVALID = 0xD800
U_UNDEF   = 0xD801
U_ROW     = 0xD802   # + row index (254 rows)
U_ASTRAL  = 0xD900   # + index into the astral list (1792 entries)

def ident(name) = name.downcase.gsub(/[^a-z0-9]/, "_")

def cached(name, kind)
  path = CACHE && File.join(CACHE, "#{name}.#{kind}")
  return File.read(path) if path && File.exist?(path)
  text = yield
  if path
    FileUtils.mkdir_p(CACHE)
    File.write(path, text)
  end
  text
end

# ---- the decode automaton: { bytes => [:f, cps] | [:u] | [:i] }, leads implied ----
def dump_decode(enc)
  text = cached(enc, "dec") do
    out = +""
    probe = lambda do |bytes|
      ec = Encoding::Converter.new(enc, "UTF-8")
      src = bytes.pack("C*")
      hex = src.unpack1("H*")
      dst = +""
      case (r = ec.primitive_convert(src, dst, nil, nil, 0))
      when :finished then out << "#{hex}\tF #{dst.codepoints.map { |c| c.to_s(16) }.join(' ')}\n"; :done
      when :undefined_conversion then out << "#{hex}\tU\n"; :done
      when :invalid_byte_sequence
        info = ec.primitive_errinfo
        want = bytes.size == 1 ? [1, 0] : [bytes.size - 1, 1]
        raise "#{enc} #{hex}: invalid with #{info[3].bytesize}/#{info[4].bytesize}" unless [info[3].bytesize, info[4].bytesize] == want
        out << "#{hex}\tI\n"; :done
      when :incomplete_input then :more
      else raise "#{enc} #{hex}: #{r}"
      end
    end
    256.times do |b1|
      next unless probe.([b1]) == :more
      256.times do |b2|
        next unless probe.([b1, b2]) == :more
        256.times do |b3|
          next unless probe.([b1, b2, b3]) == :more
          256.times { |b4| probe.([b1, b2, b3, b4]) == :more and raise "#{enc}: a five-byte character" }
        end
      end
    end
    out
  end
  map = {}
  text.each_line(chomp: true) do |l|
    hex, v = l.split("\t")
    k = [hex].pack("H*").bytes
    parts = v.split
    map[k] = case parts[0]
             when "F" then [:f, parts[1..].map { |x| x.to_i(16) }]
             when "U" then [:u]
             else [:i]
             end
  end
  map
end

# ---- the encoder: { code point => bytes } ----
def dump_encode(enc)
  text = cached(enc, "enc") do
    out = +""
    ec = Encoding::Converter.new("UTF-8", enc)
    (0..0x10FFFF).each do |cp|
      next if cp >= 0xD800 && cp <= 0xDFFF
      src = [cp].pack("U")
      dst = "".b
      r = ec.primitive_convert(src, dst, nil, nil, Encoding::Converter::PARTIAL_INPUT)
      if r == :source_buffer_empty && src.empty? && !dst.empty?
        out << "#{cp.to_s(16)}\t#{dst.unpack1('H*')}\n"
      else
        ec = Encoding::Converter.new("UTF-8", enc)
      end
    end
    out
  end
  map = {}
  text.each_line(chomp: true) do |l|
    cp, hex = l.split("\t")
    map[cp.to_i(16)] = [hex].pack("H*").bytes
  end
  map
end

# the name CRuby's transcoder table has for the encoding: error messages and
# the error readers answer it ("WINDOWS-1252", "MACROMAN")
def tname(enc)
  ec = Encoding::Converter.new("UTF-8", enc)
  src = +"\u{10FFFD}"
  dst = +""
  r = ec.primitive_convert(src, dst)
  return enc unless r == :undefined_conversion
  ec.primitive_errinfo[2]
end

def c_array(io, decl, vals, per_line: 12, fmt: "0x%04x")
  io << "#{decl} = {\n"
  vals.each_slice(per_line) { |s| io << "  " << s.map { |v| fmt % v }.join(",") << ",\n" }
  io << "};\n"
end

# ---------------- single-byte ----------------
def gen_single(io)
  io << "/* Single-byte encodings, #{RUBY_DESCRIPTION[/\Aruby \S+/]}. Generated by tools/gen_transcode_tables.rb. */\n"
  entries = []
  SINGLE.each do |enc|
    id = ident(enc)
    dec = dump_decode(enc)
    encm = dump_encode(enc)
    raise "#{enc}: not single-byte" unless dec.keys.all? { |k| k.size == 1 }
    tab = Array.new(256, 0xFFFF)
    dec.each do |k, v|
      raise "#{enc}: an invalid byte" if v[0] == :i
      next unless v[0] == :f
      raise "#{enc}: #{k} gives #{v[1]}" unless v[1].size == 1 && v[1][0] < 0xFFFF
      tab[k[0]] = v[1][0]
    end
    ascii = (0..0x7F).all? { |b| tab[b] == b && encm[b] == [b] }
    singles = encm.select { |cp, bs| bs.size == 1 && !(ascii && cp < 0x80) }.sort
    xtra = encm.select { |_, bs| bs.size > 1 }.sort
    raise "#{enc}: an extra of #{xtra.map { |_, b| b.size }.max} bytes" if xtra.any? { |_, b| b.size > 3 }
    c_array(io, "static const uint16_t sp_tcs_#{id}_dec[256]", tab)
    c_array(io, "static const uint16_t sp_tcs_#{id}_ecp[#{singles.size}]", singles.map(&:first)) unless singles.empty?
    c_array(io, "static const uint8_t sp_tcs_#{id}_eb[#{singles.size}]", singles.map { |_, b| b[0] }, per_line: 16, fmt: "0x%02x") unless singles.empty?
    unless xtra.empty?
      io << "static const sp_tc_xtra sp_tcs_#{id}_xtra[#{xtra.size}] = {\n"
      xtra.each { |cp, bs| io << "  {0x%04x,%d,{%s}},\n" % [cp, bs.size, (bs + [0, 0, 0]).first(3).map { |b| "0x%02x" % b }.join(",")] }
      io << "};\n"
    end
    entries << [enc, id, tname(enc), ascii, singles.size, xtra.size]
  end
  io << "static const sp_tc_sb sp_tc_sb_tabs[] = {\n"
  entries.each do |enc, id, tn, ascii, n, nx|
    io << "  {\"#{enc}\",\"#{tn}\",sp_tcs_#{id}_dec,#{n.zero? ? 'NULL' : "sp_tcs_#{id}_ecp"},#{n.zero? ? 'NULL' : "sp_tcs_#{id}_eb"},#{n},#{nx.zero? ? 'NULL' : "sp_tcs_#{id}_xtra"},#{nx},#{ascii ? 1 : 0}},\n"
  end
  io << "};\n#define SP_TC_SB_COUNT #{entries.size}\n"
end

# ---------------- multi-byte ----------------
class Pool
  attr_reader :data
  def initialize = (@data = []; @seen = {})
  # the offset of vals in the pool, shared with an equal run added before
  def add(vals)
    @seen[vals] ||= begin
      off = @data.size
      @data.concat(vals)
      off
    end
  end
end

# GB18030's four-byte characters as a count from 0x81308130
def gb_lin(b) = (((b[0] - 0x81) * 10 + (b[1] - 0x30)) * 126 + (b[2] - 0x81)) * 10 + (b[3] - 0x30)

def runs(pairs)   # sorted [[lin, cp]] -> [[lin, cp, count]] where both rise by one
  out = []
  pairs.each do |lin, cp|
    last = out.last
    if last && last[0] + last[2] == lin && last[1] + last[2] == cp then last[2] += 1
    else out << [lin, cp, 1]
    end
  end
  out
end

def gen_multi(group, encs, io)
  io << "/* Multi-byte encodings (#{encs.join(', ')}), #{RUBY_DESCRIPTION[/\Aruby \S+/]}. Generated by tools/gen_transcode_tables.rb. */\n"
  units = Pool.new
  pages = Pool.new
  descs = []
  encs.each do |enc|
    id = ident(enc)
    dec = dump_decode(enc)
    encm = dump_encode(enc)
    gb = enc == "GB18030"
    four = {}
    if gb
      four = dec.select { |k, _| k.size == 4 }
      dec = dec.reject { |k, _| k.size >= 3 }
    end
    astral = []
    unit = lambda do |v|
      case v[0]
      when :i then U_INVALID
      when :u then U_UNDEF
      else
        raise "#{enc}: a character of #{v[1].size} code points" unless v[1].size == 1
        cp = v[1][0]
        if cp > 0xFFFF
          astral << cp
          raise "#{enc}: too many astral characters" if astral.size > 0x700
          U_ASTRAL + astral.size - 1
        else
          raise "#{enc}: U+%04X collides with a marker" % cp if cp >= 0xD800 && cp <= 0xDFFF
          cp
        end
      end
    end
    rows = []   # [lo, hi, off]
    prefixes = Hash.new { |h, k| h[k] = {} }
    dec.each_key { |k| (1...k.size).each { |n| prefixes[n][k[0, n]] = true } }
    # the row under a prefix: a listed sequence is its unit, a longer prefix a row of its own
    build = lambda do |prefix|
      vals = Array.new(256, U_INVALID)
      256.times do |b|
        k = prefix + [b]
        if dec.key?(k) then vals[b] = unit.(dec[k])
        elsif prefixes[k.size].key?(k) then vals[b] = U_ROW + build.(k)
        end
      end
      (0x30..0x39).each { |b| vals[b] = U_INVALID } if gb && prefix.size == 1
      used = (0..255).select { |b| vals[b] != U_INVALID }
      lo = used.min || 0
      hi = used.max || 0
      rows << [lo, hi, units.add(vals[lo..hi])]
      raise "#{enc}: too many rows" if rows.size > 254
      rows.size - 1
    end
    l1 = Array.new(256, U_INVALID)
    256.times do |b|
      if dec.key?([b]) then l1[b] = unit.(dec[[b]])
      elsif prefixes[1].key?([b]) || (gb && b >= 0x81 && b <= 0xFE) then l1[b] = U_ROW + build.([b])
      end
    end

    # --- encode ---
    euc = encm.values.any? { |b| b.size == 3 }
    code = lambda do |bs|
      case bs.size
      when 1 then bs[0]
      when 2
        raise "#{enc}: a two-byte code that reads as three" if euc && bs[0] < 0x80
        (bs[0] << 8) | bs[1]
      when 3
        raise "#{enc}: three bytes #{bs.inspect}" unless bs[0] == 0x8F && bs[1] >= 0xA1 && bs[2] >= 0xA1
        ((bs[1] & 0x7F) << 8) | bs[2]
      end
    end
    (0..0x7F).each { |cp| raise "#{enc}: U+%04X is not the byte" % cp unless encm[cp] == [cp] }
    pidx = Array.new(256, 0)
    east = []
    four_enc = []
    encm.each do |cp, bs|
      next if cp < 0x80
      if bs.size == 4
        raise "#{enc}: four bytes" unless gb
        four_enc << [gb_lin(bs), cp]
        next
      end
      c = code.(bs)
      raise "#{enc}: code 0 for U+%04X" % cp if c.zero?
      if cp > 0xFFFF then east << [cp, c]
      else (pidx[cp >> 8] = :used)
      end
    end
    256.times do |hi|
      next unless pidx[hi] == :used
      page = Array.new(256) { |lo| (b = encm[(hi << 8) | lo]) && b.size < 4 && ((hi << 8) | lo) >= 0x80 ? code.(b) : 0 }
      pidx[hi] = pages.add(page) / 256 + 1
    end
    c_array(io, "static const uint16_t sp_tcm_#{id}_l1[256]", l1)
    io << "static const sp_tc_row sp_tcm_#{id}_rows[#{rows.size}] = {\n"
    rows.each_slice(6) { |s| io << "  " << s.map { |lo, hi, off| "{0x%02x,0x%02x,%d}" % [lo, hi, off] }.join(",") << ",\n" }
    io << "};\n"
    c_array(io, "static const uint32_t sp_tcm_#{id}_astral[#{astral.size}]", astral, per_line: 8, fmt: "0x%05x") unless astral.empty?
    c_array(io, "static const uint16_t sp_tcm_#{id}_pidx[256]", pidx, per_line: 16, fmt: "%d")
    unless east.empty?
      east.sort!
      io << "static const sp_tc_ast sp_tcm_#{id}_east[#{east.size}] = {\n"
      east.each_slice(6) { |s| io << "  " << s.map { |cp, c| "{0x%05x,0x%04x}" % [cp, c] }.join(",") << ",\n" }
      io << "};\n"
    end
    nd = ne = 0
    if gb
      drun = runs(four.select { |_, v| v[0] == :f }.map { |k, v| [gb_lin(k), v[1][0]] }.sort)
      erun = runs(four_enc.sort)
      nd = drun.size
      ne = erun.size
      raise "GB18030: the encoder's runs do not rise" unless erun.each_cons(2).all? { |a, b| a[1] < b[1] }
      io << "static const sp_tc_range sp_tcm_#{id}_drun[#{nd}] = {\n"
      drun.each_slice(4) { |s| io << "  " << s.map { |l, c, n| "{%d,0x%05x,%d}" % [l, c, n] }.join(",") << ",\n" }
      io << "};\n"
      erun.sort_by! { |r| r[1] }
      io << "static const sp_tc_range sp_tcm_#{id}_erun[#{ne}] = {\n"
      erun.each_slice(4) { |s| io << "  " << s.map { |l, c, n| "{%d,0x%05x,%d}" % [l, c, n] }.join(",") << ",\n" }
      io << "};\n"
    end
    descs << "  {\"#{enc}\",\"#{tname(enc)}\",sp_tcm_#{id}_l1,sp_tcm_#{id}_rows,sp_tcm_#{group}_units," \
             "#{astral.empty? ? 'NULL' : "sp_tcm_#{id}_astral"},sp_tcm_#{id}_pidx,sp_tcm_#{group}_pages," \
             "#{east.empty? ? 'NULL' : "sp_tcm_#{id}_east"},#{east.size}," \
             "#{gb ? "sp_tcm_#{id}_drun" : 'NULL'},#{nd},#{gb ? "sp_tcm_#{id}_erun" : 'NULL'},#{ne},#{euc ? 1 : 0},#{gb ? 1 : 0}},\n"
  end
  c_array(io, "static const uint16_t sp_tcm_#{group}_units[#{units.data.size}]", units.data)
  c_array(io, "static const uint16_t sp_tcm_#{group}_pages[#{pages.data.size}]", pages.data)
  io << "static const sp_tc_mb sp_tc_mb_#{group}_tabs[] = {\n" << descs.join << "};\n"
  io << "#define SP_TC_MB_#{group.upcase}_COUNT #{encs.size}\n"
  STDERR.puts "#{group}: units #{units.data.size * 2} bytes, pages #{pages.data.size * 2} bytes"
end

# UTF8-MAC, the names macOS gave files: UTF-8 with the letters taken apart.
# A letter is the pair of the one it is built on and a mark, and either can
# be a pair again. Hangul is computed.
def gen_mac(io)
  io << "/* generated by tools/gen_transcode_tables.rb from CRuby #{RUBY_VERSION} -- do not edit */\n"
  parts = {}
  (0x80..0xFFFF).each do |c|
    next if (0xD800..0xDFFF).cover?(c) || (0xAC00..0xD7A3).cover?(c)
    s = [c].pack("U")
    d = s.encode("UTF8-MAC").dup.force_encoding("UTF-8")
    parts[d.codepoints] = c unless d == s
  end
  joins = {}
  rows = parts.map do |d, c|
    a = d.size > 2 ? parts.fetch(d[0..-2]) : d[0]
    b = d.size > 1 ? d[-1] : 0
    joins[[a, b]] = c if d.pack("U*").force_encoding("UTF8-MAC").encode("UTF-8") == [c].pack("U")
    [c, a, b]
  end.sort
  io << "static const uint16_t sp_tc_mac_apart[#{rows.size}][3] = {   /* a letter, and the two it is; a lone other form has 0 */\n"
  rows.each_slice(6) { |l| io << "  " << l.map { |x| "{0x%04x,0x%04x,0x%04x}" % x }.join(",") << ",\n" }
  io << "};\n"
  js = joins.map { |(a, b), c| [a, b, c] }.sort
  io << "static const uint16_t sp_tc_mac_join[#{js.size}][3] = {   /* the two that join, and their letter */\n"
  js.each_slice(6) { |l| io << "  " << l.map { |x| "{0x%04x,0x%04x,0x%04x}" % x }.join(",") << ",\n" }
  io << "};\n"
end

only = ARGV
if only.empty? || only.include?("mac")
  File.open(File.join(ROOT, "lib/sp_transcode_mac.h"), "w") { |f| gen_mac(f) }
end
if only.empty? || only.include?("sb")
  File.open(File.join(ROOT, "lib/sp_transcode_sb.h"), "w") { |f| gen_single(f) }
end
MULTI.each do |group, encs|
  next unless only.empty? || only.include?(group)
  File.open(File.join(ROOT, "lib/sp_transcode_mb_#{group}.h"), "w") { |f| gen_multi(group, encs, f) }
end
