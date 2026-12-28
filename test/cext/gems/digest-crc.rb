# gem: digest-crc 0.7.0
# options: --int-overflow=promote
require "digest/crc1"
require "digest/crc5"
require "digest/crc8"
require "digest/crc8_1wire"
require "digest/crc15"
require "digest/crc16"
require "digest/crc16_ccitt"
require "digest/crc16_dnp"
require "digest/crc16_genibus"
require "digest/crc16_kermit"
require "digest/crc16_modbus"
require "digest/crc16_qt"
require "digest/crc16_usb"
require "digest/crc16_x_25"
require "digest/crc16_xmodem"
require "digest/crc16_zmodem"
require "digest/crc24"
require "digest/crc32"
require "digest/crc32c"
require "digest/crc32_bzip2"
require "digest/crc32_jam"
require "digest/crc32_mpeg"
require "digest/crc32_posix"
require "digest/crc32_xfer"
require "digest/crc64"
require "digest/crc64_jones"
require "digest/crc64_nvme"
require "digest/crc64_xz"
# the gem loads its extensions under CRuby alone (and that of CRC32Jam nowhere)
require "digest/crc5/crc5_ext"
require "digest/crc8/crc8_ext"
require "digest/crc8_1wire/crc8_1wire_ext"
require "digest/crc15/crc15_ext"
require "digest/crc16/crc16_ext"
require "digest/crc16_ccitt/crc16_ccitt_ext"
require "digest/crc16_dnp/crc16_dnp_ext"
require "digest/crc16_genibus/crc16_genibus_ext"
require "digest/crc16_kermit/crc16_kermit_ext"
require "digest/crc16_modbus/crc16_modbus_ext"
require "digest/crc16_usb/crc16_usb_ext"
require "digest/crc16_x_25/crc16_x_25_ext"
require "digest/crc16_xmodem/crc16_xmodem_ext"
require "digest/crc16_zmodem/crc16_zmodem_ext"
require "digest/crc24/crc24_ext"
require "digest/crc32/crc32_ext"
require "digest/crc32c/crc32c_ext"
require "digest/crc32_bzip2/crc32_bzip2_ext"
require "digest/crc32_mpeg/crc32_mpeg_ext"
require "digest/crc32_posix/crc32_posix_ext"
require "digest/crc32_xfer/crc32_xfer_ext"
require "digest/crc64/crc64_ext"
require "digest/crc64_jones/crc64_jones_ext"
require "digest/crc64_nvme/crc64_nvme_ext"
require "digest/crc64_xz/crc64_xz_ext"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

BYTES = Array.new(700) { |i| (i * 31 + 7) & 255 }.pack("C*")
[Digest::CRC1, Digest::CRC5, Digest::CRC8, Digest::CRC8_1Wire, Digest::CRC15, Digest::CRC16, Digest::CRC16CCITT,
 Digest::CRC16DNP, Digest::CRC16Genibus, Digest::CRC16Kermit, Digest::CRC16Modbus, Digest::CRC16QT, Digest::CRC16USB,
 Digest::CRC16X25, Digest::CRC16XModem, Digest::CRC16ZModem, Digest::CRC24, Digest::CRC32, Digest::CRC32c,
 Digest::CRC32BZip2, Digest::CRC32Jam, Digest::CRC32MPEG, Digest::CRC32POSIX, Digest::CRC32XFER, Digest::CRC64,
 Digest::CRC64Jones, Digest::CRC64NVMe, Digest::CRC64XZ].each do |crc|
  try("#{crc}") { [crc.implementation, crc.checksum("123456789"), crc.hexdigest("123456789"), crc.checksum(BYTES), crc.checksum("")] }
  try("#{crc} digest") { [crc.digest("abc"), crc.new.digest_length, crc.new.block_length] }
end
try("in parts") do
  c = Digest::CRC32.new
  same = c.update("1234")
  c << "567" << "89"
  [same.equal?(c), c.checksum, c.hexdigest, c.digest, c.to_s, c.length, c.size, c == Digest::CRC32.hexdigest("123456789")]
end
try("reset") { c = Digest::CRC64.new; c << "junk"; c.reset; c << "123456789"; c.hexdigest }
try("hexdigest!") { c = Digest::CRC16.new; c << "123456789"; [c.hexdigest!, c.checksum] }
try("a digest of one more") { c = Digest::CRC32.new; c << "abc"; [c.digest("123456789"), c.hexdigest("123456789"), c.hexdigest] }
try("dup") { c = Digest::CRC24.new; c << "12345"; d = c.dup; c << "6789"; [c.checksum, d.checksum] }
try("base64") { Digest::CRC32.base64digest("123456789") }
try("pack") { [Digest::CRC32.pack(0xcbf43926), Digest::CRC5.pack(0x19), Digest::CRC64.pack(2**63 + 5)] }
try("file") do
  File.binwrite("crc.bin", BYTES)
  [Digest::CRC32.file("crc.bin").hexdigest, Digest::CRC32.file("crc.bin").checksum == Digest::CRC32.checksum(BYTES)]
ensure
  File.delete("crc.bin")
end
try("frozen data") { Digest::CRC32c.checksum("frozen".freeze) }
try("utf8") { Digest::CRC8.hexdigest("gr\u00fc\u00dfe") }
try("nil") { Digest::CRC32.new.update(nil) }
try("integer") { Digest::CRC16.checksum(12) }
class Text
  def to_str = "123456789"
end
try("to_str") { Digest::CRC32.checksum(Text.new) }
try("no width") { Digest::CRC.new.update("x") }
try("no width pack") { Digest::CRC.pack(1) }
class CRC4 < Digest::CRC
  WIDTH = 4
  INIT_CRC = 0
  REFLECT_INPUT = true
  TABLE = (0...256).map { |i| 8.times { i = i.odd? ? (i >> 1) ^ 0xc : i >> 1 }; i }.freeze
end
try("a CRC of one's own") { [CRC4.implementation, CRC4.checksum("123456789"), CRC4.hexdigest("123456789")] }
class Tagged < Digest::CRC32
  def update(data) = super("tag:" + data)
end
try("a subclass that calls super") { [Tagged.checksum("a"), Digest::CRC32.checksum("tag:a")] }
try("many") { c = Digest::CRC32.new; 5000.times { |i| c << "row #{i}\n" }; c.hexdigest }
