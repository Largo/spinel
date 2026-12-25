# The default gems that Fluxpinel tells RubyGems about have the versions of
# the packages of spinel (lib/rubygems/spinel/default).
dir = File.expand_path("../../lib/rubygems/spinel/default", __dir__)
specs = Dir.children(dir).sort.to_h do |f|
  text = File.read(File.join(dir, f))
  name, version = text[/s\.name = "([^"]+)"/, 1], text[/s\.version = "([^"]+)"/, 1]
  puts "#{f}: the file name is not #{name}-#{version}" unless f == "#{name}-#{version}.gemspec"
  puts "#{f}: no stub line" unless text.include?("# stub: #{name} #{version} ruby lib")
  # RubyGems finds a default gem by the files that a program can require
  files = text[/s\.files = \[(.*?)\]/m, 1].to_s.scan(/"lib\/([^"]+)\.rb"/).flatten
  puts "#{f}: no files" if files.empty?
  [name, version]
end

require "base64"
require "bigdecimal"
require "csv"
require "date"
require "erb"
require "fileutils"
require "json"
require "logger"
require "optparse"
require "pathname"
require "psych"
require "stringio"
require "strscan"
require "tempfile"
require "timeout"
require "tsort"
require "uri"
require "zlib"
{
  "base64" => Base64::VERSION, "bigdecimal" => BigDecimal::VERSION, "csv" => CSV::VERSION,
  "date" => Date::VERSION, "erb" => ERB::VERSION, "fileutils" => FileUtils::VERSION,
  "json" => JSON::VERSION, "logger" => Logger::VERSION, "optparse" => OptionParser::VERSION,
  "pathname" => Pathname::VERSION, "psych" => Psych::VERSION, "stringio" => StringIO::VERSION,
  "strscan" => StringScanner::Version, "tempfile" => Tempfile::VERSION, "timeout" => Timeout::VERSION,
  "tsort" => TSort::VERSION, "uri" => URI::VERSION, "zlib" => Zlib::VERSION
}.each do |name, version|
  puts "#{name}: the package is #{version}, the gem #{specs[name].inspect}" unless specs[name] == version
end
puts "done"
