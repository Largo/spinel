# ErrorHighlight, which CRuby has before the program. Rails asks it where
# in a line an error began (Thread::Backtrace::Location#spot in Active
# Support). Fluxpinel keeps no column of a call for a backtrace, so the
# answer is nil, as error_highlight gives for an error it cannot place.
module ErrorHighlight
  VERSION = "0.7.0"

  def self.spot(obj, **_opts)
    nil
  end

  module CoreExt
  end
end
