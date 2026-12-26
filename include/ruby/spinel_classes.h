/* The classes and modules of rb_c*, rb_m* and rb_e* past the ones the core of
 * the extension layer uses itself (ruby.h, ruby/spinel_record.h): the variable,
 * the Ruby name, and whether it is a module. One list for the header, the
 * recorder and the runtime. */
#ifndef SPINEL_RUBY_CLASSES_H
#define SPINEL_RUBY_CLASSES_H
#define SP_CEXT_CLASSES(X)                                                                             \
  X(rb_cEncoding, "Encoding", 0) X(rb_cNilClass, "NilClass", 0) X(rb_cTrueClass, "TrueClass", 0)       \
  X(rb_cFalseClass, "FalseClass", 0) X(rb_cProc, "Proc", 0) X(rb_cRange, "Range", 0)                   \
  X(rb_cRegexp, "Regexp", 0) X(rb_cStruct, "Struct", 0) X(rb_cThread, "Thread", 0)                     \
  X(rb_cTime, "Time", 0) X(rb_cMethod, "Method", 0) X(rb_cRational, "Rational", 0)                     \
  X(rb_cComplex, "Complex", 0) X(rb_cFile, "File", 0) X(rb_cRandom, "Random", 0) X(rb_cDir, "Dir", 0)  \
  X(rb_cBinding, "Binding", 0) X(rb_mComparable, "Comparable", 1) X(rb_mEnumerable, "Enumerable", 1)   \
  X(rb_mGC, "GC", 1) X(rb_mProcess, "Process", 1) X(rb_mMath, "Math", 1)                               \
  X(rb_eIndexError, "IndexError", 0) X(rb_eKeyError, "KeyError", 0) X(rb_eIOError, "IOError", 0)       \
  X(rb_eNameError, "NameError", 0) X(rb_eNoMethodError, "NoMethodError", 0)                            \
  X(rb_eLoadError, "LoadError", 0) X(rb_eScriptError, "ScriptError", 0)                                \
  X(rb_eSecurityError, "SecurityError", 0) X(rb_eInterrupt, "Interrupt", 0)                            \
  X(rb_eSignal, "SignalException", 0) X(rb_eFatal, "Exception", 0)                                     \
  X(rb_eZeroDivError, "ZeroDivisionError", 0) X(rb_eFloatDomainError, "FloatDomainError", 0)           \
  X(rb_eThreadError, "ThreadError", 0) X(rb_eEncodingError, "EncodingError", 0)                        \
  X(rb_eEncCompatError, "Encoding::CompatibilityError", 0) X(rb_eStopIteration, "StopIteration", 0)    \
  X(rb_eRegexpError, "RegexpError", 0) X(rb_eSyntaxError, "SyntaxError", 0)                            \
  X(rb_eLocalJumpError, "LocalJumpError", 0) X(rb_eSysStackError, "SystemStackError", 0)               \
  X(rb_eMathDomainError, "Math::DomainError", 0) X(rb_cEnumerator, "Enumerator", 0)                    \
  X(rb_cUnboundMethod, "UnboundMethod", 0) X(rb_cMatch, "MatchData", 0) X(rb_cStat, "File::Stat", 0)   \
  X(rb_mWaitReadable, "IO::WaitReadable", 1) X(rb_mWaitWritable, "IO::WaitWritable", 1)                \
  X(rb_mErrno, "Errno", 1) X(rb_mFileTest, "FileTest", 1) X(rb_eSystemExit, "SystemExit", 0)           \
  X(rb_eIOTimeoutError, "IO::TimeoutError", 0)                                                         \
  X(rb_eNoMatchingPatternError, "NoMatchingPatternError", 0)                                           \
  X(rb_eNoMatchingPatternKeyError, "NoMatchingPatternKeyError", 0)
#endif
