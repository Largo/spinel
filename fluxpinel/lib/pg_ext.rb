# pg_ext.rb -- the native methods of the pg gem, in Ruby over libpq.
# Fluxpinel loads no C extension, so `require "pg_ext"` of the gem gets this
# file. The Ruby files of the gem run unchanged on it.
#
# The differences from the extension:
# - A PG::Result copies its rows out of libpq when it is made, and libpq's
#   copy is freed at once. PG::Result#clear only marks the result.
# - The collector does not close a connection that is never finished.
# - Large objects, Connection#trace and the binary format of an Array or of
#   COPY raise NotImplementedError.

module PG
  module LibPQ # :nodoc:
    native_func :malloc, [:int], :int, "sp_ffi_malloc"
    native_func :calloc, [:int], :int, "sp_ffi_calloc"
    native_func :free, [:int], :void, "sp_ffi_free"
    native_func :strlen, [:int], :int, "sp_ffi_strlen"
    native_func :read_bytes, [:int, :int], :cbinstr, "sp_ffi_read_bytes"
    native_func :write_bytes, [:int, :string, :int, :int], :void, "sp_ffi_write_bytes"
    native_func :get_int, [:int, :int], :int, "sp_ffi_get_int"
    native_func :put_int, [:int, :int, :int], :void, "sp_ffi_put_int"

    ffi_lib "pq"

    # A pointer is a :long: the address, with 0 for NULL.
    ffi_callback :notice_receiver, [:long, :long], :void
    ffi_callback :notice_processor, [:long, :str], :void

    ffi_func :PQlibVersion, [], :int
    ffi_func :PQisthreadsafe, [], :int
    ffi_func :PQfreemem, [:long], :void

    ffi_func :PQconnectStart, [:str], :long
    ffi_func :PQconnectPoll, [:long], :int
    ffi_func :PQconnectdb, [:str], :long
    ffi_func :PQfinish, [:long], :void
    ffi_func :PQreset, [:long], :void
    ffi_func :PQresetStart, [:long], :int
    ffi_func :PQresetPoll, [:long], :int
    ffi_func :PQping, [:str], :int
    ffi_func :PQconndefaults, [], :long
    ffi_func :PQconninfoParse, [:str, :long], :long
    ffi_func :PQconninfo, [:long], :long
    ffi_func :PQconninfoFree, [:long], :void

    ffi_func :PQdb, [:long], :str
    ffi_func :PQuser, [:long], :str
    ffi_func :PQpass, [:long], :str
    ffi_func :PQhost, [:long], :str
    ffi_func :PQhostaddr, [:long], :str
    ffi_func :PQport, [:long], :str
    ffi_func :PQoptions, [:long], :str
    ffi_func :PQstatus, [:long], :int
    ffi_func :PQtransactionStatus, [:long], :int
    ffi_func :PQparameterStatus, [:long, :str], :long
    ffi_func :PQprotocolVersion, [:long], :int
    ffi_func :PQserverVersion, [:long], :int
    ffi_func :PQerrorMessage, [:long], :str
    ffi_func :PQsocket, [:long], :int
    ffi_func :PQbackendPID, [:long], :int
    ffi_func :PQconnectionNeedsPassword, [:long], :int
    ffi_func :PQconnectionUsedPassword, [:long], :int
    ffi_func :PQsslInUse, [:long], :int
    ffi_func :PQsslAttribute, [:long, :str], :long
    ffi_func :PQclientEncoding, [:long], :int
    ffi_func :pg_encoding_to_char, [:int], :str
    ffi_func :PQsetClientEncoding, [:long, :str], :int
    ffi_func :PQsetErrorVerbosity, [:long, :int], :int
    ffi_func :PQsetErrorContextVisibility, [:long, :int], :int
    ffi_func :PQsetNoticeReceiver, [:long, :notice_receiver, :long], :long
    ffi_func :PQsetNoticeProcessor, [:long, :notice_processor, :long], :long

    ffi_func :PQsendQuery, [:long, :str], :int
    ffi_func :PQsendQueryParams, [:long, :str, :int, :long, :long, :long, :long, :int], :int
    ffi_func :PQsendPrepare, [:long, :str, :str, :int, :long], :int
    ffi_func :PQsendQueryPrepared, [:long, :str, :int, :long, :long, :long, :int], :int
    ffi_func :PQsendDescribePrepared, [:long, :str], :int
    ffi_func :PQsendDescribePortal, [:long, :str], :int
    ffi_func :PQsendClosePrepared, [:long, :str], :int
    ffi_func :PQsendClosePortal, [:long, :str], :int
    ffi_func :PQsetSingleRowMode, [:long], :int
    ffi_func :PQgetResult, [:long], :long
    ffi_func :PQconsumeInput, [:long], :int
    ffi_func :PQisBusy, [:long], :int
    ffi_func :PQsetnonblocking, [:long, :int], :int
    ffi_func :PQisnonblocking, [:long], :int
    ffi_func :PQflush, [:long], :int
    ffi_func :PQnotifies, [:long], :long
    ffi_func :PQputCopyData, [:long, :binstr, :int], :int
    ffi_func :PQputCopyEnd, [:long, :long], :int
    ffi_func :PQgetCopyData, [:long, :long, :int], :int

    ffi_func :PQgetCancel, [:long], :long
    ffi_func :PQfreeCancel, [:long], :void
    ffi_func :PQcancel, [:long, :long, :int], :int

    ffi_func :PQpipelineStatus, [:long], :int
    ffi_func :PQenterPipelineMode, [:long], :int
    ffi_func :PQexitPipelineMode, [:long], :int
    ffi_func :PQpipelineSync, [:long], :int
    ffi_func :PQsendFlushRequest, [:long], :int

    ffi_func :PQescapeStringConn, [:long, :long, :binstr, :long, :long], :long
    ffi_func :PQescapeString, [:long, :binstr, :long], :long
    ffi_func :PQencryptPasswordConn, [:long, :str, :str, :str], :long

    ffi_func :PQmakeEmptyPGresult, [:long, :int], :long
    ffi_func :PQclear, [:long], :void
    ffi_func :PQresultStatus, [:long], :int
    ffi_func :PQresStatus, [:int], :str
    ffi_func :PQresultErrorMessage, [:long], :str
    ffi_func :PQresultVerboseErrorMessage, [:long, :int, :int], :long
    ffi_func :PQresultErrorField, [:long, :int], :long
    ffi_func :PQntuples, [:long], :int
    ffi_func :PQnfields, [:long], :int
    ffi_func :PQbinaryTuples, [:long], :int
    ffi_func :PQfname, [:long, :int], :str
    ffi_func :PQftable, [:long, :int], :uint32
    ffi_func :PQftablecol, [:long, :int], :int
    ffi_func :PQfformat, [:long, :int], :int
    ffi_func :PQftype, [:long, :int], :uint32
    ffi_func :PQfmod, [:long, :int], :int
    ffi_func :PQfsize, [:long, :int], :int
    ffi_func :PQgetvalue, [:long, :int, :int], :long
    ffi_func :PQgetisnull, [:long, :int, :int], :int
    ffi_func :PQgetlength, [:long, :int, :int], :int
    ffi_func :PQnparams, [:long], :int
    ffi_func :PQparamtype, [:long, :int], :uint32
    ffi_func :PQcmdStatus, [:long], :str
    ffi_func :PQcmdTuples, [:long], :str
    ffi_func :PQoidValue, [:long], :uint32

    INT32 = 5
    INT64 = 7

    # The names of PostgreSQL's encodings that Ruby has under another name
    ENCODINGS = {
      "UTF8" => Encoding::UTF_8, "SQL_ASCII" => Encoding::BINARY, "LATIN1" => Encoding::ISO_8859_1,
    }.freeze

    class << self
      # The String of a char pointer, or nil for NULL
      def text(address, encoding = Encoding::UTF_8)
        return if address == 0

        read_bytes(address, strlen(address)).force_encoding(encoding)
      end

      def encoding(name)
        ENCODINGS[name] || Encoding.find(name)
      rescue ArgumentError
        Encoding::BINARY
      end

      # The Array of Hashes of a PQconninfoOption list
      def conninfo(address)
        options = []
        at = address
        until (keyword = get_int(at, INT64)) == 0
          strings = Array.new(5) { |i| text(get_int(at + 8 + i * 8, INT64)) }
          options << { keyword: text(keyword), envvar: strings[0], compiled: strings[1], val: strings[2],
                       label: strings[3], dispchar: strings[4], dispsize: get_int(at + 48, INT32) }.compact
          at += 56
        end
        options
      ensure
        PQconninfoFree(address)
      end
    end
  end

  module Constants
    {
      CONNECTION_OK: 0, CONNECTION_BAD: 1, CONNECTION_STARTED: 2, CONNECTION_MADE: 3,
      CONNECTION_AWAITING_RESPONSE: 4, CONNECTION_AUTH_OK: 5, CONNECTION_SETENV: 6, CONNECTION_SSL_STARTUP: 7,
      CONNECTION_NEEDED: 8, CONNECTION_CHECK_WRITABLE: 9, CONNECTION_CONSUME: 10, CONNECTION_GSS_STARTUP: 11,
      CONNECTION_CHECK_TARGET: 12, CONNECTION_CHECK_STANDBY: 13, CONNECTION_ALLOCATED: 14,
      PGRES_POLLING_FAILED: 0, PGRES_POLLING_READING: 1, PGRES_POLLING_WRITING: 2, PGRES_POLLING_OK: 3,
      PQTRANS_IDLE: 0, PQTRANS_ACTIVE: 1, PQTRANS_INTRANS: 2, PQTRANS_INERROR: 3, PQTRANS_UNKNOWN: 4,
      PQERRORS_TERSE: 0, PQERRORS_DEFAULT: 1, PQERRORS_VERBOSE: 2, PQERRORS_SQLSTATE: 3,
      PQSHOW_CONTEXT_NEVER: 0, PQSHOW_CONTEXT_ERRORS: 1, PQSHOW_CONTEXT_ALWAYS: 2,
      PQPING_OK: 0, PQPING_REJECT: 1, PQPING_NO_RESPONSE: 2, PQPING_NO_ATTEMPT: 3,
      INV_WRITE: 0x20000, INV_READ: 0x40000, SEEK_SET: 0, SEEK_CUR: 1, SEEK_END: 2,
      PGRES_EMPTY_QUERY: 0, PGRES_COMMAND_OK: 1, PGRES_TUPLES_OK: 2, PGRES_COPY_OUT: 3, PGRES_COPY_IN: 4,
      PGRES_BAD_RESPONSE: 5, PGRES_NONFATAL_ERROR: 6, PGRES_FATAL_ERROR: 7, PGRES_COPY_BOTH: 8,
      PGRES_SINGLE_TUPLE: 9, PGRES_PIPELINE_SYNC: 10, PGRES_PIPELINE_ABORTED: 11,
      PQ_PIPELINE_OFF: 0, PQ_PIPELINE_ON: 1, PQ_PIPELINE_ABORTED: 2,
      INVALID_OID: 0, InvalidOid: 0, DEF_PGPORT: 5432,
    }.each { |name, value| const_set(name, value) }

    {
      SEVERITY: "S", SEVERITY_NONLOCALIZED: "V", SQLSTATE: "C", MESSAGE_PRIMARY: "M", MESSAGE_DETAIL: "D",
      MESSAGE_HINT: "H", STATEMENT_POSITION: "P", INTERNAL_POSITION: "p", INTERNAL_QUERY: "q", CONTEXT: "W",
      SOURCE_FILE: "F", SOURCE_LINE: "L", SOURCE_FUNCTION: "R", SCHEMA_NAME: "s", TABLE_NAME: "t",
      COLUMN_NAME: "c", DATATYPE_NAME: "d", CONSTRAINT_NAME: "n",
    }.each { |name, code| const_set(:"PG_DIAG_#{name}", code.ord) }
  end
  include Constants

  IS_BINARY_GEM = false

  class << self
    def library_version = LibPQ.PQlibVersion
    def isthreadsafe = LibPQ.PQisthreadsafe != 0
    alias is_threadsafe? isthreadsafe
    alias threadsafe? isthreadsafe
    def init_openssl(_do_ssl, _do_crypto) = nil
    def init_ssl(_do_ssl) = nil
  end

  # ---- errors ----

  class Error < StandardError
    attr_reader :connection, :result
    alias error message
  end
  class ServerError < Error; end
  class UnableToSend < Error; end
  class ConnectionBad < Error; end
  class InvalidResultStatus < Error; end
  class NoResultError < Error; end
  class InvalidChangeOfResultFields < Error; end

  # The class of each SQLSTATE: the code, the class, the class of codes that
  # it descends from, and the class of codes that it stands for
  ERROR_CLASSES = <<~CODES.each_line.with_object({}) do |line, classes|
    03000 SqlStatementNotYetComplete - 03
    08000 ConnectionException - 08
    08003 ConnectionDoesNotExist 08
    08006 ConnectionFailure 08
    08001 SqlclientUnableToEstablishSqlconnection 08
    08004 SqlserverRejectedEstablishmentOfSqlconnection 08
    08007 TransactionResolutionUnknown 08
    08P01 ProtocolViolation 08
    09000 TriggeredActionException - 09
    0A000 FeatureNotSupported - 0A
    0B000 InvalidTransactionInitiation - 0B
    0F000 LocatorException - 0F
    0F001 LEInvalidSpecification 0F
    0L000 InvalidGrantor - 0L
    0LP01 InvalidGrantOperation 0L
    0P000 InvalidRoleSpecification - 0P
    0Z000 DiagnosticsException - 0Z
    0Z002 StackedDiagnosticsAccessedWithoutActiveHandler 0Z
    10608 InvalidArgumentForXquery - 10
    20000 CaseNotFound - 20
    21000 CardinalityViolation - 21
    22000 DataException - 22
    2202E ArraySubscriptError 22
    22021 CharacterNotInRepertoire 22
    22008 DatetimeFieldOverflow 22
    22012 DivisionByZero 22
    22005 ErrorInAssignment 22
    2200B EscapeCharacterConflict 22
    22022 IndicatorOverflow 22
    22015 IntervalFieldOverflow 22
    2201E InvalidArgumentForLog 22
    22014 InvalidArgumentForNtile 22
    22016 InvalidArgumentForNthValue 22
    2201F InvalidArgumentForPowerFunction 22
    2201G InvalidArgumentForWidthBucketFunction 22
    22018 InvalidCharacterValueForCast 22
    22007 InvalidDatetimeFormat 22
    22019 InvalidEscapeCharacter 22
    2200D InvalidEscapeOctet 22
    22025 InvalidEscapeSequence 22
    22P06 NonstandardUseOfEscapeCharacter 22
    22010 InvalidIndicatorParameterValue 22
    22023 InvalidParameterValue 22
    22013 InvalidPrecedingOrFollowingSize 22
    2201B InvalidRegularExpression 22
    2201W InvalidRowCountInLimitClause 22
    2201X InvalidRowCountInResultOffsetClause 22
    2202H InvalidTablesampleArgument 22
    2202G InvalidTablesampleRepeat 22
    22009 InvalidTimeZoneDisplacementValue 22
    2200C InvalidUseOfEscapeCharacter 22
    2200G MostSpecificTypeMismatch 22
    22004 NullValueNotAllowed 22
    22002 NullValueNoIndicatorParameter 22
    22003 NumericValueOutOfRange 22
    2200H SequenceGeneratorLimitExceeded 22
    22026 StringDataLengthMismatch 22
    22001 StringDataRightTruncation 22
    22011 SubstringError 22
    22027 TrimError 22
    22024 UnterminatedCString 22
    2200F ZeroLengthCharacterString 22
    22P01 FloatingPointException 22
    22P02 InvalidTextRepresentation 22
    22P03 InvalidBinaryRepresentation 22
    22P04 BadCopyFileFormat 22
    22P05 UntranslatableCharacter 22
    22P07 DatumVersionMismatch 22
    2200L NotAnXmlDocument 22
    2200M InvalidXmlDocument 22
    2200N InvalidXmlContent 22
    2200S InvalidXmlComment 22
    2200T InvalidXmlProcessingInstruction 22
    22030 DuplicateJsonObjectKeyValue 22
    22031 InvalidArgumentForSqlJsonDatetimeFunction 22
    22032 InvalidJsonText 22
    22033 InvalidSqlJsonSubscript 22
    22034 MoreThanOneSqlJsonItem 22
    22035 NoSqlJsonItem 22
    22036 NonNumericSqlJsonItem 22
    22037 NonUniqueKeysInAJsonObject 22
    22038 SingletonSqlJsonItemRequired 22
    22039 SqlJsonArrayNotFound 22
    2203A SqlJsonMemberNotFound 22
    2203B SqlJsonNumberNotFound 22
    2203C SqlJsonObjectNotFound 22
    2203D TooManyJsonArrayElements 22
    2203E TooManyJsonObjectMembers 22
    2203F SqlJsonScalarRequired 22
    2203G SqlJsonItemCannotBeCastToTargetType 22
    23000 IntegrityConstraintViolation - 23
    23001 RestrictViolation 23
    23502 NotNullViolation 23
    23503 ForeignKeyViolation 23
    23505 UniqueViolation 23
    23514 CheckViolation 23
    23P01 ExclusionViolation 23
    24000 InvalidCursorState - 24
    25000 InvalidTransactionState - 25
    25001 ActiveSqlTransaction 25
    25002 BranchTransactionAlreadyActive 25
    25008 HeldCursorRequiresSameIsolationLevel 25
    25003 InappropriateAccessModeForBranchTransaction 25
    25004 InappropriateIsolationLevelForBranchTransaction 25
    25005 NoActiveSqlTransactionForBranchTransaction 25
    25006 ReadOnlySqlTransaction 25
    25007 SchemaAndDataStatementMixingNotSupported 25
    25P01 NoActiveSqlTransaction 25
    25P02 InFailedSqlTransaction 25
    25P03 IdleInTransactionSessionTimeout 25
    25P04 TransactionTimeout 25
    26000 InvalidSqlStatementName - 26
    27000 TriggeredDataChangeViolation - 27
    28000 InvalidAuthorizationSpecification - 28
    28P01 InvalidPassword 28
    2B000 DependentPrivilegeDescriptorsStillExist - 2B
    2BP01 DependentObjectsStillExist 2B
    2D000 InvalidTransactionTermination - 2D
    2F000 SqlRoutineException - 2F
    2F005 SREFunctionExecutedNoReturnStatement 2F
    2F002 SREModifyingSqlDataNotPermitted 2F
    2F003 SREProhibitedSqlStatementAttempted 2F
    2F004 SREReadingSqlDataNotPermitted 2F
    34000 InvalidCursorName - 34
    38000 ExternalRoutineException - 38
    38001 EREContainingSqlNotPermitted 38
    38002 EREModifyingSqlDataNotPermitted 38
    38003 EREProhibitedSqlStatementAttempted 38
    38004 EREReadingSqlDataNotPermitted 38
    39000 ExternalRoutineInvocationException - 39
    39001 ERIEInvalidSqlstateReturned 39
    39004 ERIENullValueNotAllowed 39
    39P01 ERIETriggerProtocolViolated 39
    39P02 ERIESrfProtocolViolated 39
    39P03 ERIEEventTriggerProtocolViolated 39
    3B000 SavepointException - 3B
    3B001 SEInvalidSpecification 3B
    3D000 InvalidCatalogName - 3D
    3F000 InvalidSchemaName - 3F
    40000 TransactionRollback - 40
    40002 TRIntegrityConstraintViolation 40
    40001 TRSerializationFailure 40
    40003 TRStatementCompletionUnknown 40
    40P01 TRDeadlockDetected 40
    42000 SyntaxErrorOrAccessRuleViolation - 42
    42601 SyntaxError 42
    42501 InsufficientPrivilege 42
    42846 CannotCoerce 42
    42803 GroupingError 42
    42P20 WindowingError 42
    42P19 InvalidRecursion 42
    42830 InvalidForeignKey 42
    42602 InvalidName 42
    42622 NameTooLong 42
    42939 ReservedName 42
    42804 DatatypeMismatch 42
    42P18 IndeterminateDatatype 42
    42P21 CollationMismatch 42
    42P22 IndeterminateCollation 42
    42809 WrongObjectType 42
    428C9 GeneratedAlways 42
    42703 UndefinedColumn 42
    42883 UndefinedFunction 42
    42P01 UndefinedTable 42
    42P02 UndefinedParameter 42
    42704 UndefinedObject 42
    42701 DuplicateColumn 42
    42P03 DuplicateCursor 42
    42P04 DuplicateDatabase 42
    42723 DuplicateFunction 42
    42P05 DuplicatePstatement 42
    42P06 DuplicateSchema 42
    42P07 DuplicateTable 42
    42712 DuplicateAlias 42
    42710 DuplicateObject 42
    42702 AmbiguousColumn 42
    42725 AmbiguousFunction 42
    42P08 AmbiguousParameter 42
    42P09 AmbiguousAlias 42
    42P10 InvalidColumnReference 42
    42611 InvalidColumnDefinition 42
    42P11 InvalidCursorDefinition 42
    42P12 InvalidDatabaseDefinition 42
    42P13 InvalidFunctionDefinition 42
    42P14 InvalidPstatementDefinition 42
    42P15 InvalidSchemaDefinition 42
    42P16 InvalidTableDefinition 42
    42P17 InvalidObjectDefinition 42
    44000 WithCheckOptionViolation - 44
    53000 InsufficientResources - 53
    53100 DiskFull 53
    53200 OutOfMemory 53
    53300 TooManyConnections 53
    53400 ConfigurationLimitExceeded 53
    54000 ProgramLimitExceeded - 54
    54001 StatementTooComplex 54
    54011 TooManyColumns 54
    54023 TooManyArguments 54
    55000 ObjectNotInPrerequisiteState - 55
    55006 ObjectInUse 55
    55P02 CantChangeRuntimeParam 55
    55P03 LockNotAvailable 55
    55P04 UnsafeNewEnumValueUsage 55
    57000 OperatorIntervention - 57
    57014 QueryCanceled 57
    57P01 AdminShutdown 57
    57P02 CrashShutdown 57
    57P03 CannotConnectNow 57
    57P04 DatabaseDropped 57
    57P05 IdleSessionTimeout 57
    58000 SystemError - 58
    58030 IoError 58
    58P01 UndefinedFile 58
    58P02 DuplicateFile 58
    58P03 FileNameTooLong 58
    F0000 ConfigFileError - F0
    F0001 LockFileExists F0
    HV000 FdwError - HV
    HV005 FdwColumnNameNotFound HV
    HV002 FdwDynamicParameterValueNeeded HV
    HV010 FdwFunctionSequenceError HV
    HV021 FdwInconsistentDescriptorInformation HV
    HV024 FdwInvalidAttributeValue HV
    HV007 FdwInvalidColumnName HV
    HV008 FdwInvalidColumnNumber HV
    HV004 FdwInvalidDataType HV
    HV006 FdwInvalidDataTypeDescriptors HV
    HV091 FdwInvalidDescriptorFieldIdentifier HV
    HV00B FdwInvalidHandle HV
    HV00C FdwInvalidOptionIndex HV
    HV00D FdwInvalidOptionName HV
    HV090 FdwInvalidStringLengthOrBufferLength HV
    HV00A FdwInvalidStringFormat HV
    HV009 FdwInvalidUseOfNullPointer HV
    HV014 FdwTooManyHandles HV
    HV001 FdwOutOfMemory HV
    HV00P FdwNoSchemas HV
    HV00J FdwOptionNameNotFound HV
    HV00K FdwReplyHandle HV
    HV00Q FdwSchemaNotFound HV
    HV00R FdwTableNotFound HV
    HV00L FdwUnableToCreateExecution HV
    HV00M FdwUnableToCreateReply HV
    HV00N FdwUnableToEstablishConnection HV
    P0000 PlpgsqlError - P0
    P0001 RaiseException P0
    P0002 NoDataFound P0
    P0003 TooManyRows P0
    P0004 AssertFailure P0
    XX000 InternalError - XX
    XX001 DataCorrupted XX
    XX002 IndexCorrupted XX
  CODES
    code, name, base, group = line.split
    klass = const_set(name, Class.new(classes.fetch(base, ServerError)))
    classes[code] = klass
    classes[group] = klass if group
  end

  # ---- coders ----

  class Coder
    TIMESTAMP_DB_UTC = 0x0
    TIMESTAMP_DB_LOCAL = 0x1
    TIMESTAMP_APP_UTC = 0x0
    TIMESTAMP_APP_LOCAL = 0x2
    FORMAT_ERROR_MASK = 0xc
    FORMAT_ERROR_TO_RAISE = 0x4
    FORMAT_ERROR_TO_STRING = 0x8
    FORMAT_ERROR_TO_PARTIAL = 0xc

    # A coder of the binary format: format 1 unless the caller names one.
    # lib/pg/coder.rb reopens the module with the initialize of the gem.
    module BinaryFormatting
      def initialize(**kwargs)
        super(format: 1, **kwargs)
      end
    end

    attr_accessor :name
    attr_reader :oid, :format, :flags

    def self.allocate
      coder = super
      coder.instance_exec { @oid = @format = @flags = 0 }
      coder
    end

    def self.new(*args, **kwargs, &block)
      coder = allocate
      coder.send(:initialize, *args, **kwargs, &block)
      coder
    end

    def oid=(oid)
      @oid = Integer(oid)
    end

    def format=(format)
      @format = Integer(format)
    end

    def flags=(flags)
      @flags = Integer(flags)
    end
  end

  # The encode of a coder for a value of the query: nil is NULL.
  module Encode # :nodoc:
    def encode(value, _encoding = nil)
      value.nil? ? nil : __encode(value)
    end
  end

  # The decode of a coder for a value of a result
  module Decode # :nodoc:
    def decode(string, _tuple = nil, _field = nil)
      string.nil? ? nil : __decode(string)
    end
  end

  class SimpleCoder < Coder; end
  class SimpleEncoder < SimpleCoder; end
  class SimpleDecoder < SimpleCoder; end

  class CompositeCoder < Coder
    attr_reader :elements_type, :dimensions

    def elements_type=(coder)
      raise TypeError, "wrong elements type #{coder.inspect} (expected some kind of PG::Coder)" unless coder.nil? || coder.is_a?(Coder)

      @elements_type = coder
    end

    def needs_quotation=(value)
      @no_quotation = !value
    end

    def needs_quotation? = !@no_quotation
    def delimiter = @delimiter || ","

    def delimiter=(delimiter)
      raise ArgumentError, "delimiter size must be one byte" if delimiter.bytesize != 1

      @delimiter = delimiter.dup.freeze
    end

    def dimensions=(dimensions)
      raise ArgumentError, "dimensions must be nil or >= 0" if dimensions&.negative?

      @dimensions = dimensions
    end
  end
  class CompositeEncoder < CompositeCoder; end
  class CompositeDecoder < CompositeCoder; end

  class CopyCoder < Coder
    def type_map = @type_map || TypeMapAllStrings::DEFAULT

    def type_map=(map)
      raise TypeError, "wrong argument type #{map.class} (expected kind of PG::TypeMap)" unless map.is_a?(TypeMap)

      @type_map = map
    end

    def delimiter = @delimiter || "\t"

    def delimiter=(delimiter)
      raise ArgumentError, "delimiter size must be one byte" if delimiter.bytesize != 1

      @delimiter = delimiter.dup.freeze
    end

    def null_string = @null_string || "\\N"

    def null_string=(string)
      @null_string = String.new(string).freeze
    end
  end
  class CopyEncoder < CopyCoder; end
  class CopyDecoder < CopyCoder; end

  class RecordCoder < Coder
    def type_map = @type_map || TypeMapAllStrings::DEFAULT

    def type_map=(map)
      raise TypeError, "wrong argument type #{map.class} (expected kind of PG::TypeMap)" unless map.is_a?(TypeMap)

      @type_map = map
    end
  end
  class RecordEncoder < RecordCoder; end
  class RecordDecoder < RecordCoder; end

  module TextEncoder
    class Boolean < SimpleEncoder
      include Encode

      private def __encode(value)
        case value
        when true then "t"
        when false then "f"
        else value.to_s
        end
      end
    end

    class Integer < SimpleEncoder
      include Encode

      private def __encode(value)
        case value
        when ::Integer, ::Float then value.to_s
        when ::String then Kernel.Integer(value, 10).to_s
        else value.to_i.to_s
        end
      end
    end

    class Float < SimpleEncoder
      include Encode

      private def __encode(value)
        value = Kernel.Float(value)
        return value.to_s unless value.finite?

        text = value.to_s
        # "1.0e+20" as "1e20"
        text.include?("e") ? text.sub(/\.0(?=e)/, "").sub("e+", "e").sub(/e-0/, "e-") : text
      end
    end

    class String < SimpleEncoder
      include Encode

      private def __encode(value) = value.to_s
    end

    class Bytea < SimpleEncoder
      include Encode

      private def __encode(value) = "\\x#{value.to_s.unpack1("H*")}"
    end

    class Identifier < SimpleEncoder
      include Encode

      private def __encode(value)
        return value.map { |part| quote(part.to_s) }.join(".") if value.is_a?(::Array)

        quote(value.to_s)
      end

      private def quote(name)
        raise ArgumentError, "string contains null byte" if name.include?("\0")

        "\"#{name.gsub('"', '""')}\""
      end
    end

    class Array < CompositeEncoder
      include Encode

      private def __encode(value)
        value.is_a?(::Array) ? array(value, 1) : value.to_s
      end

      private def array(values, dimension)
        if dimensions && dimension != dimensions && (values.empty? || values.any? { |v| !v.is_a?(::Array) })
          raise ArgumentError, "less array dimensions to encode (#{dimension}) than expected (#{dimensions})"
        end
        parts = values.map do |value|
          if value.nil? then "NULL"
          elsif value.is_a?(::Array) && (dimensions.nil? || dimension < dimensions) then array(value, dimension + 1)
          else
            text = elements_type ? elements_type.encode(value) : value.to_s
            needs_quotation? ? quote(text) : text
          end
        end
        "{#{parts.join(delimiter)}}"
      end

      private def quote(text)
        plain = !text.empty? && !text.casecmp?("NULL") && !text.include?(delimiter) && !text.match?(/["\\{}\s]/)
        plain ? text : "\"#{text.gsub(/["\\]/) { |c| "\\#{c}" }}\""
      end
    end

    class QuotedLiteral < CompositeEncoder
      include Encode

      private def __encode(value)
        text = elements_type ? elements_type.encode(value) : value.to_s
        "'#{text.gsub("'", "''")}'"
      end
    end

    class ToBase64 < CompositeEncoder
      include Encode

      private def __encode(value)
        [elements_type ? elements_type.encode(value) : value.to_s].pack("m0")
      end
    end

    class CopyRow < CopyEncoder
      include Encode

      private def __encode(row)
        fields = row.each_with_index.map do |value, i|
          coder = type_map.__encoder(value, i)
          text = coder ? coder.encode(value) : value&.to_s
          next null_string if text.nil?

          text.gsub(/[\\\n\r\t]|#{Regexp.escape(delimiter)}/) { |c| "\\#{c}" }
        end
        "#{fields.join(delimiter)}\n"
      end
    end

    class Record < RecordEncoder
      include Encode

      private def __encode(row)
        fields = row.each_with_index.map do |value, i|
          coder = type_map.__encoder(value, i)
          text = coder ? coder.encode(value) : value&.to_s
          text && "\"#{text.gsub(/["\\]/) { |c| c * 2 }}\""
        end
        "(#{fields.join(",")})"
      end
    end

    class << self
      private def init_numeric
        require "bigdecimal"
        const_set(:Numeric, Class.new(SimpleEncoder) do
          include Encode

          private def __encode(value) = value.is_a?(BigDecimal) ? value.to_s("F") : value.to_s
        end)
      end
    end
  end

  module TextDecoder
    class Boolean < SimpleDecoder
      include Decode

      private def __decode(string) = string == "t"
    end

    class Integer < SimpleDecoder
      include Decode

      private def __decode(string) = string.to_i
    end

    class Float < SimpleDecoder
      include Decode

      private def __decode(string)
        case string
        when "NaN" then ::Float::NAN
        when "Infinity" then ::Float::INFINITY
        when "-Infinity" then -::Float::INFINITY
        else string.to_f
        end
      end
    end

    class String < SimpleDecoder
      include Decode

      private def __decode(string) = string
    end

    class Bytea < SimpleDecoder
      include Decode

      private def __decode(string) = Connection.unescape_bytea(string)
    end

    class Identifier < SimpleDecoder
      include Decode

      private def __decode(string)
        string.scan(/"((?:[^"]|"")*)"|([^.]+)/).map { |quoted, plain| quoted ? quoted.gsub('""', '"') : plain }
      end
    end

    class Timestamp < SimpleDecoder
      include Decode

      PATTERN = /\A(\d{4,})-(\d\d)-(\d\d)(?:[ T](\d\d):(\d\d)(?::(\d\d)(?:\.(\d+))?)?)?([+-]\d\d(?::?\d\d){0,2}|Z)?( BC)?\z/
      private_constant :PATTERN

      private def __decode(string)
        match = PATTERN.match(string)
        return string unless match

        year = match[1].to_i
        year = 1 - year if match[9]
        subsec = match[7] ? Rational(match[7].to_i, 10**match[7].size) : 0
        parts = [year, match[2].to_i, match[3].to_i, match[4].to_i, match[5].to_i, match[6].to_i + subsec]
        time =
          if match[8]
            # an offset of the text stays the one of the Time
            seconds = offset(match[8])
            return (::Time.utc(*parts) - seconds).getlocal(seconds)
          elsif flags & TIMESTAMP_DB_LOCAL != 0
            ::Time.local(*parts)
          else
            ::Time.utc(*parts)
          end
        flags & TIMESTAMP_APP_LOCAL != 0 ? time.getlocal : time.getutc
      end

      private def offset(text)
        return 0 if text == "Z"

        hours, minutes, seconds = text[1..].scan(/\d\d/).map(&:to_i)
        total = hours * 3600 + minutes.to_i * 60 + seconds.to_i
        text.start_with?("-") ? -total : total
      end
    end

    class Array < CompositeDecoder
      include Decode

      private def __decode(string)
        # the bounds of a dimension ("[0:1]={1,2}") carry no value
        at = string.start_with?("[") ? string.index("=") + 1 : 0
        value, = array(string, at)
        value
      end

      # The Array at the brace of string, and the index after it
      private def array(string, at)
        values = []
        at += 1
        return values, at + 1 if string[at] == "}"

        plain = /[^#{Regexp.escape(delimiter)}}]*/
        loop do
          case string[at]
          when "{"
            value, at = array(string, at)
            values << value
          when '"'
            quoted = string.match(/\G"((?:[^"\\]|\\.)*)"/m, at)
            values << element(quoted[1].gsub(/\\(.)/m, '\1'))
            at = quoted.end(0)
          else
            token = string.match(/\G#{plain}/, at)
            values << (token[0] == "NULL" ? nil : element(token[0]))
            at = token.end(0)
          end
          at += 1
          return values, at if string[at - 1] != delimiter
        end
      end

      private def element(text) = elements_type ? elements_type.decode(text) : text
    end

    class FromBase64 < CompositeDecoder
      include Decode

      private def __decode(string)
        bytes = string.unpack1("m")
        elements_type ? elements_type.decode(bytes) : bytes
      end
    end

    class CopyRow < CopyDecoder
      include Decode

      ESCAPES = { "b" => "\b", "f" => "\f", "n" => "\n", "r" => "\r", "t" => "\t", "v" => "\v" }.freeze
      private_constant :ESCAPES

      private def __decode(line)
        # split at each delimiter that no backslash takes
        fields = line.chomp("\n").scan(/\G((?:\\.|[^\\#{Regexp.escape(delimiter)}])*)(?:#{Regexp.escape(delimiter)}|\z)/m)
        fields.pop if fields.size > 1 && !line.chomp("\n").end_with?(delimiter)
        fields.each_with_index.map do |(field), i|
          next if field == null_string

          # \141 and \x61 are a byte each, by its number
          text = field.b.gsub(/\\(?:([0-7]{1,3})|x(\h{1,2})|(.))/mn) do
            $1 ? ($1.to_i(8) & 0xff).chr : $2 ? $2.hex.chr : ESCAPES.fetch($3, $3)
          end.force_encoding(field.encoding)
          coder = type_map.__decoder(nil, i)
          coder ? coder.decode(text, nil, i) : text
        end
      end
    end

    class Record < RecordDecoder
      include Decode

      private def __decode(string)
        fields = string[1...-1].scan(/\G(?:"((?:[^"\\]|\\.|"")*)"|([^,]*))(,|\z)/m)
        fields.pop if fields.size > 1 && fields[-2][2].empty?
        fields.each_with_index.map do |(quoted, plain, _), i|
          next if quoted.nil? && plain.empty?

          text = quoted ? quoted.gsub(/\\(.)|""/m) { $1 || '"' } : plain
          coder = type_map.__decoder(nil, i)
          coder ? coder.decode(text, nil, i) : text
        end
      end
    end

    class << self
      private def init_date
        require "date"
        const_set(:Date, Class.new(SimpleDecoder) do
          include Decode

          private def __decode(string)
            match = /\A(\d{4,})-(\d\d)-(\d\d)\z/.match(string)
            return string unless match

            ::Date.new(match[1].to_i, match[2].to_i, match[3].to_i, ::Date::GREGORIAN)
          end
        end)
      end

      private def init_numeric
        require "bigdecimal"
        const_set(:Numeric, Class.new(SimpleDecoder) do
          include Decode

          private def __decode(string) = BigDecimal(string)
        end)
      end

      private def init_inet
        require "ipaddr"
        const_set(:Inet, Class.new(SimpleDecoder) do
          include Decode

          private def __decode(string) = IPAddr.new(string)
        end)
      end
    end
  end

  # The seconds between the epochs of Ruby and of PostgreSQL (2000-01-01)
  POSTGRES_EPOCH = 946_684_800
  private_constant :POSTGRES_EPOCH

  module BinaryEncoder
    class Boolean < SimpleEncoder
      include Coder::BinaryFormatting
      include Encode

      private def __encode(value)
        case value
        when true, 1 then "\1".b
        when false, 0 then "\0".b
        else raise TypeError, "wrong data for binary boolean converter: #{value.inspect}"
        end
      end
    end

    { Int2: "s>", Int4: "l>", Int8: "q>", Float4: "g", Float8: "G" }.each do |name, template|
      const_set(name, Class.new(SimpleEncoder) do
        include Coder::BinaryFormatting
        include Encode

        define_method(:__encode) { |value| [template.match?(/g/i) ? value.to_f : value.to_i].pack(template) }
        private :__encode
      end)
    end

    class String < SimpleEncoder
      include Coder::BinaryFormatting
      include Encode

      private def __encode(value) = value.to_s
    end

    class Bytea < String; end

    class Timestamp < SimpleEncoder
      include Coder::BinaryFormatting
      include Encode

      private def __encode(value)
        if value.is_a?(::String)
          return [(1 << 63) - 1].pack("q>") if value.casecmp?("infinity")
          return [-(1 << 63)].pack("q>") if value.casecmp?("-infinity")
        end
        if flags & TIMESTAMP_DB_LOCAL != 0
          # the wall clock of the local zone is what the database keeps
          value = value.getlocal
          value = ::Time.utc(value.year, value.month, value.day, value.hour, value.min, value.sec + value.subsec)
        end
        [((value.to_r - POSTGRES_EPOCH) * 1_000_000).to_i].pack("q>")
      end
    end

    class Date < SimpleEncoder
      include Coder::BinaryFormatting
      include Encode

      private def __encode(value)
        if value.is_a?(::String)
          return [0x7fffffff].pack("l>") if value.casecmp?("infinity")
          return [-0x80000000].pack("l>") if value.casecmp?("-infinity")
        end
        [value.jd - 2_451_545].pack("l>")
      end
    end

    class Array < CompositeEncoder
      include Coder::BinaryFormatting
      def encode(*) = raise(NotImplementedError, "the binary format of an Array")
    end

    class FromBase64 < CompositeEncoder
      include Coder::BinaryFormatting
      include Encode

      private def __encode(value)
        (elements_type ? elements_type.encode(value) : value.to_s).unpack1("m")
      end
    end

    class CopyRow < CopyEncoder
      include Coder::BinaryFormatting
      def encode(*) = raise(NotImplementedError, "the binary format of COPY")
    end
  end

  module BinaryDecoder
    class Boolean < SimpleDecoder
      include Coder::BinaryFormatting
      include Decode

      private def __decode(string) = string != "\0"
    end

    class Integer < SimpleDecoder
      include Coder::BinaryFormatting
      include Decode

      private def __decode(string)
        string.unpack1({ 2 => "s>", 4 => "l>", 8 => "q>" }.fetch(string.bytesize))
      end
    end

    class Float < SimpleDecoder
      include Coder::BinaryFormatting
      include Decode

      private def __decode(string) = string.unpack1(string.bytesize == 4 ? "g" : "G")
    end

    class String < SimpleDecoder
      include Coder::BinaryFormatting
      include Decode

      private def __decode(string) = string
    end

    class Bytea < SimpleDecoder
      include Coder::BinaryFormatting
      include Decode

      private def __decode(string) = string.b
    end

    class Timestamp < SimpleDecoder
      include Coder::BinaryFormatting
      include Decode

      private def __decode(string)
        value = string.unpack1("q>")
        return "infinity" if value == (1 << 63) - 1
        return "-infinity" if value == -(1 << 63)

        time = ::Time.at(POSTGRES_EPOCH + Rational(value, 1_000_000)).getutc
        if flags & TIMESTAMP_DB_LOCAL != 0
          # the value is the wall clock of the local zone, not of UTC
          time = ::Time.local(time.year, time.month, time.day, time.hour, time.min, time.sec + time.subsec)
        end
        flags & TIMESTAMP_APP_LOCAL != 0 ? time.getlocal : time.getutc
      end
    end

    class Array < CompositeDecoder
      include Coder::BinaryFormatting
      def decode(*) = raise(NotImplementedError, "the binary format of an Array")
    end

    class ToBase64 < CompositeDecoder
      include Coder::BinaryFormatting
      include Decode

      private def __decode(string)
        text = [string].pack("m0")
        elements_type ? elements_type.decode(text) : text
      end
    end

    class CopyRow < CopyDecoder
      include Coder::BinaryFormatting
      def decode(*) = raise(NotImplementedError, "the binary format of COPY")
    end

    class << self
      private def init_date
        require "date"
        const_set(:Date, Class.new(SimpleDecoder) do
          include Coder::BinaryFormatting
          include Decode

          private def __decode(string)
            days = string.unpack1("l>")
            return "infinity" if days == 0x7fffffff
            return "-infinity" if days == -0x80000000

            ::Date.jd(days + 2_451_545, ::Date::GREGORIAN)
          end
        end)
      end
    end
  end

  # ---- type maps ----

  # Each type map answers __encoder(value, index) for a parameter of a query,
  # and __decoder(result, index) for a column of a result: a coder, or nil
  # for the value as a String. result is nil for a row of COPY.
  class TypeMap
    module DefaultTypeMappable
      def default_type_map = @default_type_map || TypeMapAllStrings::DEFAULT

      def default_type_map=(map)
        raise TypeError, "wrong argument type #{map.class} (expected kind of PG::TypeMap)" unless map.is_a?(TypeMap)

        @default_type_map = map
      end

      def with_default_type_map(map)
        copy = dup
        copy.default_type_map = map
        copy
      end
    end

    def query_param_encoders(params) = params.each_with_index.map { |value, i| __encoder(value, i) }

    def __fit_to_query(_params) = nil # :nodoc:
    def __fit_to_result(_result) = self # :nodoc:

    def __encoder(_value, _index) # :nodoc:
      raise NotImplementedError, "type map #{self.class} is not suitable to map query params"
    end

    def __decoder(_result, _index) # :nodoc:
      raise NotImplementedError, "type map #{self.class} is not suitable to map result values"
    end

    # The value of a column, for the maps that decode in Ruby
    def __value(result, tuple, index, decoder) # :nodoc:
      text = result.__text(tuple, index)
      # (a String of its own for each read, as the gem makes one)
      decoder && !text.nil? ? decoder.decode(text, tuple, index) : text&.dup
    end
  end

  class TypeMapAllStrings < TypeMap
    def __encoder(_value, _index) = nil
    def __decoder(_result, _index) = nil

    DEFAULT = new.freeze # :nodoc:
  end

  class TypeMapByClass < TypeMap
    include DefaultTypeMappable

    def []=(klass, coder)
      @coders ||= {}
      coder.nil? ? @coders.delete(klass) : @coders[klass] = coder
    end

    def [](klass) = @coders&.[](klass)
    def coders = (@coders || {}).dup
    def __fit_to_query(params) = default_type_map.__fit_to_query(params)

    def __encoder(value, index)
      coders = @coders || {}
      klass = value.class
      coder = coders[klass]
      coder = coders[klass.ancestors.find { |k| coders[k] }] unless coder
      coder = send(coder, value) if coder.is_a?(Symbol)
      coder = coder.call(value) unless coder.nil? || coder.is_a?(Coder)
      coder || default_type_map.__encoder(value, index)
    end
  end

  class TypeMapByMriType < TypeMap
    include DefaultTypeMappable

    TYPES = %w[T_FIXNUM T_TRUE T_FALSE T_FLOAT T_BIGNUM T_COMPLEX T_RATIONAL T_ARRAY T_STRING T_SYMBOL T_OBJECT
               T_CLASS T_MODULE T_REGEXP T_HASH T_STRUCT T_FILE T_DATA].freeze
    private_constant :TYPES

    def []=(type, coder)
      raise ArgumentError, "unknown mri_type \"#{type}\"" unless TYPES.include?(type)

      (@coders ||= {})[type] = coder
    end

    def [](type) = @coders&.[](type)
    def coders = TYPES.to_h { |type| [type, self[type]] }
    def __fit_to_query(params) = default_type_map.__fit_to_query(params)

    def __encoder(value, index)
      coder = self[type_of(value)]
      coder = send(coder, value) if coder.is_a?(Symbol)
      coder = coder.call(value) unless coder.nil? || coder.is_a?(Coder)
      coder || default_type_map.__encoder(value, index)
    end

    private def type_of(value)
      case value
      when ::Integer then value.bit_length < 63 ? "T_FIXNUM" : "T_BIGNUM"
      when true then "T_TRUE"
      when false then "T_FALSE"
      when ::Float then "T_FLOAT"
      when Complex then "T_COMPLEX"
      when Rational then "T_RATIONAL"
      when ::Array then "T_ARRAY"
      when ::String then "T_STRING"
      when Symbol then "T_SYMBOL"
      when Class then "T_CLASS"
      when Module then "T_MODULE"
      when Regexp then "T_REGEXP"
      when Hash then "T_HASH"
      when Struct then "T_STRUCT"
      when IO then "T_FILE"
      else "T_OBJECT"
      end
    end
  end

  class TypeMapByColumn < TypeMap
    include DefaultTypeMappable

    attr_reader :coders

    def initialize(coders)
      coders.each do |coder|
        next if coder.nil? || coder.is_a?(Coder)

        raise ArgumentError, "argument has invalid type #{coder.class} (should be nil or some kind of PG::Coder)"
      end
      @coders = coders.dup.freeze
    end

    def __fit_to_query(params)
      if params.size != @coders.size
        raise ArgumentError, "number of result fields (#{params.size}) does not match number of mapped columns (#{@coders.size})"
      end
      default_type_map.__fit_to_query(params)
    end

    def __fit_to_result(result)
      if result.nfields != @coders.size
        raise ArgumentError, "number of result fields (#{result.nfields}) does not match number of mapped columns (#{@coders.size})"
      end
      self
    end

    def __encoder(value, index) = @coders[index] || default_type_map.__encoder(value, index)
    def __decoder(result, index) = @coders[index] || default_type_map.__decoder(result, index)
  end

  class TypeMapByOid < TypeMap
    include DefaultTypeMappable

    def self.allocate
      map = super
      map.instance_exec { @tables = [{}, {}] }
      map
    end

    def self.new(*args, **kwargs, &block)
      map = allocate
      map.send(:initialize, *args, **kwargs, &block)
      map
    end

    def add_coder(coder)
      raise ArgumentError, "invalid format code #{coder.format}" unless [0, 1].include?(coder.format)

      table(coder.format)[coder.oid] = coder
      self
    end

    def rm_coder(format, oid)
      raise ArgumentError, "invalid format code #{format}" unless [0, 1].include?(format)

      table(format).delete(oid)
    end

    def coders = table(0).values + table(1).values
    def max_rows_for_online_lookup = @max_rows || 10

    def max_rows_for_online_lookup=(rows)
      @max_rows = Integer(rows)
    end

    def build_column_map(result)
      map = TypeMapByColumn.new(Array.new(result.nfields) { |i| table(result.fformat(i))[result.ftype(i)] })
      map.default_type_map = default_type_map
      map
    end

    def __decoder(result, index)
      table(result.fformat(index))[result.ftype(index)] || default_type_map.__decoder(result, index)
    end

    private def table(format) = @tables[format]
  end

  class TypeMapInRuby < TypeMap
    include DefaultTypeMappable

    def fit_to_result(_result) = self
    def fit_to_query(_params) = nil
    def fit_to_copy_get = 0

    def typecast_result_value(result, tuple, field)
      default_type_map.__value(result, tuple, field, default_type_map.__decoder(result, field))
    end

    def typecast_query_param(value, field) = default_type_map.__encoder(value, field)

    def __fit_to_query(params) = fit_to_query(params)

    def __fit_to_result(result)
      map = fit_to_result(result)
      raise TypeError, "wrong return type from fit_to_result: #{map.class} expected kind of PG::TypeMap" unless map.is_a?(TypeMap)

      map
    end

    def __encoder(value, index) = typecast_query_param(value, index)
    def __decoder(_result, _index) = nil
    def __value(result, tuple, index, _decoder) = typecast_result_value(result, tuple, index)
  end

  # ---- results ----

  class Result
    include Enumerable
    include Constants

    # The result at address of libpq, copied; owned is false for a result
    # that libpq frees itself (a notice).
    def self.__take(address, connection, owned = true) # :nodoc:
      result = allocate
      result.__send__(:take, address, connection)
      result
    ensure
      LibPQ.PQclear(address) if owned
    end

    class << self
      undef_method :new
      def res_status(status) = LibPQ.PQresStatus(status)
    end

    def result_status = live && @status
    def res_status(status = result_status) = LibPQ.PQresStatus(status)
    def error_message = live && @error_message
    alias result_error_message error_message

    def verbose_error_message(verbosity, _show_context)
      live
      return @error_message if verbosity == PQERRORS_DEFAULT
      return "#{@fields_of_error[PG_DIAG_SEVERITY]}:  #{@fields_of_error[PG_DIAG_MESSAGE_PRIMARY]}\n" if verbosity == PQERRORS_TERSE
      return "#{@fields_of_error[PG_DIAG_SEVERITY]}:  #{@fields_of_error[PG_DIAG_SQLSTATE]}\n" if verbosity == PQERRORS_SQLSTATE

      @verbose_message || @error_message
    end
    alias result_verbose_error_message verbose_error_message

    def error_field(code) = live && @fields_of_error&.[](Integer(code))
    alias result_error_field error_field

    def clear
      @cleared = true
      @rows = nil
      nil
    end

    def cleared? = @cleared ? true : false
    def autoclear? = false

    def check
      case @status
      when PGRES_BAD_RESPONSE, PGRES_FATAL_ERROR, PGRES_NONFATAL_ERROR, PGRES_PIPELINE_ABORTED
        state = @fields_of_error && @fields_of_error[PG_DIAG_SQLSTATE]
        klass = ERROR_CLASSES[state] || (state && ERROR_CLASSES[state[0, 2]]) || (state ? ServerError : UnableToSend)
        raise klass.new(@error_message, connection: @connection, result: self)
      end
      self
    end
    alias check_result check

    def ntuples = live && @rows.size
    alias num_tuples ntuples
    def nfields = live && @names.size
    alias num_fields nfields
    def binary_tuples = live && @binary_tuples
    def nparams = live && @param_types.size
    def paramtype(index) = live && @param_types.fetch(index)
    def cmd_status = live && @cmd_status
    def cmd_tuples = live && @cmd_tuples
    alias cmdtuples cmd_tuples
    def oid_value = live && @oid_value

    def fname(index) = live && field_name(@names[column(index)])

    def fnumber(name)
      live
      name = name.to_s
      # libpq folds a name that is not in quotes
      wanted = name.start_with?('"') ? name[1...-1].gsub('""', '"') : name.downcase
      @names.index(wanted) || raise(ArgumentError, "Unknown field: #{name}")
    end

    def ftable(index) = live && @tables[column(index)]
    def ftablecol(index) = live && @table_columns[column(index)]
    def fformat(index) = live && @formats[column(index)]
    def ftype(index) = live && @types[column(index)]
    def fmod(index) = live && @mods[column(index)]
    def fsize(index) = live && @sizes[column(index)]

    def getvalue(tuple, field)
      live
      raise ArgumentError, "invalid tuple number #{tuple}" unless tuple.between?(0, @rows.size - 1)

      value(tuple, column(field))
    end

    def getisnull(tuple, field) = __text(tuple, column(field)).nil?
    def getlength(tuple, field) = __text(tuple, column(field)).to_s.bytesize

    def __text(tuple, field) = live && @rows.fetch(tuple)[field] # :nodoc:

    def [](tuple)
      live
      raise IndexError, "Index #{tuple} is out of range" unless tuple.between?(0, @rows.size - 1)

      hash = {}
      names = fields
      row = row_values(tuple)
      names.each_with_index { |name, i| hash[name] = row[i] }
      hash
    end

    def each
      return enum_for(:each) { ntuples } unless block_given?

      ntuples.times { |i| yield self[i] }
      self
    end

    def each_row
      return enum_for(:each_row) { ntuples } unless block_given?

      ntuples.times { |i| yield row_values(i) }
      self
    end

    def fields = live && (@fields ||= @names.map { |name| field_name(name) })
    def values = Array.new(ntuples) { |i| row_values(i) }

    def column_values(index)
      index = column(index)
      Array.new(ntuples) { |i| value(i, index) }
    end

    def field_values(name)
      index = @names.index(name.to_s)
      raise IndexError, "no such field '#{name}' in result" unless index

      column_values(index)
    end

    def tuple_values(tuple)
      raise IndexError, "invalid tuple number #{tuple}" unless tuple.between?(0, ntuples - 1)

      row_values(tuple)
    end

    def tuple(index)
      raise IndexError, "Index #{index} is out of range" unless index.between?(0, ntuples - 1)

      Tuple.__make(fields, row_values(index))
    end

    def each_tuple
      return enum_for(:each_tuple) { ntuples } unless block_given?

      ntuples.times { |i| yield tuple(i) }
      self
    end

    def type_map = @type_map

    def type_map=(map)
      raise TypeError, "wrong argument type #{map.class} (expected kind of PG::TypeMap)" unless map.is_a?(TypeMap)

      @type_map = map.__fit_to_result(self)
      @decoders = nil
      map
    end

    def field_name_type = @field_name_type || :string

    def field_name_type=(type)
      raise ArgumentError, "invalid argument #{type.inspect}" unless [:string, :symbol, :static_symbol].include?(type)

      @field_name_type = type
      @fields = nil
    end

    def stream_each(&block)
      block ? stream { |result| result.each(&block) } : enum_for(:stream_each)
    end

    def stream_each_row(&block)
      block ? stream { |result| result.each_row(&block) } : enum_for(:stream_each_row)
    end

    def stream_each_tuple(&block)
      block ? stream { |result| result.each_tuple(&block) } : enum_for(:stream_each_tuple)
    end

    private

    def stream
      result = self
      while result
        result.check
        case result.result_status
        when PGRES_SINGLE_TUPLE then yield result
        when PGRES_TUPLES_OK
          raise InvalidResultStatus, "PG::Result is not in single row mode" if result.ntuples > 0

          @connection.get_last_result
          break
        else raise InvalidResultStatus, "PG::Result is not in single row mode"
        end
        result.clear unless result.equal?(self)
        result = @connection.get_result
      end
      self
    end

    def live
      raise Error, "result has been cleared" if @cleared

      true
    end

    def column(index)
      raise ArgumentError, "invalid field number #{index}" unless index.between?(0, @names.size - 1)

      index
    end

    def field_name(name) = field_name_type == :string ? name : name.to_sym

    def decoders
      map = @type_map
      @decoders ||= Array.new(@names.size) { |i| map.__decoder(self, i) }
    end

    def value(tuple, field) = @type_map.__value(self, tuple, field, decoders[field])

    def row_values(tuple)
      return Array.new(@names.size) { |i| value(tuple, i) } if @type_map.is_a?(TypeMapInRuby)

      coders = decoders
      row = @rows[tuple]
      Array.new(row.size) do |i|
        text = row[i]
        coder = coders[i]
        coder && !text.nil? ? coder.decode(text, tuple, i) : text&.dup
      end
    end

    def take(address, connection)
      pq = LibPQ
      @connection = connection
      encoding = connection.external_encoding
      @status = pq.PQresultStatus(address)
      @cmd_status = pq.PQcmdStatus(address)
      @cmd_tuples = pq.PQcmdTuples(address).to_i
      @oid_value = pq.PQoidValue(address)
      @binary_tuples = pq.PQbinaryTuples(address)
      @error_message = pq.PQresultErrorMessage(address).dup.force_encoding(encoding)
      take_error(address, encoding) if @status == PGRES_FATAL_ERROR || @status == PGRES_NONFATAL_ERROR
      @param_types = Array.new(pq.PQnparams(address)) { |i| pq.PQparamtype(address, i) }

      columns = pq.PQnfields(address)
      @names = Array.new(columns) { |i| (pq.PQfname(address, i) || "").dup.force_encoding(encoding).freeze }
      @types = Array.new(columns) { |i| pq.PQftype(address, i) }
      @formats = Array.new(columns) { |i| pq.PQfformat(address, i) }
      @mods = Array.new(columns) { |i| pq.PQfmod(address, i) }
      @sizes = Array.new(columns) { |i| pq.PQfsize(address, i) }
      @tables = Array.new(columns) { |i| pq.PQftable(address, i) }
      @table_columns = Array.new(columns) { |i| pq.PQftablecol(address, i) }
      encodings = @formats.map { |format| format == 1 ? Encoding::BINARY : encoding }
      @rows = Array.new(pq.PQntuples(address)) do |row|
        Array.new(columns) do |i|
          length = pq.PQgetlength(address, row, i)
          next if length == 0 && pq.PQgetisnull(address, row, i) == 1

          pq.read_bytes(pq.PQgetvalue(address, row, i), length).force_encoding(encodings[i])
        end
      end
      @field_name_type = connection.field_name_type
      @type_map = connection.type_map_for_results.__fit_to_result(self)
    end

    def take_error(address, encoding)
      @fields_of_error = Constants.constants.grep(/\APG_DIAG_/).to_h do |name|
        code = Constants.const_get(name)
        [code, LibPQ.text(LibPQ.PQresultErrorField(address, code), encoding)]
      end
      verbose = LibPQ.PQresultVerboseErrorMessage(address, PQERRORS_VERBOSE, PQSHOW_CONTEXT_ALWAYS)
      @verbose_message = LibPQ.text(verbose, encoding)
      LibPQ.PQfreemem(verbose)
    end
  end

  class Tuple
    include Enumerable

    def self.__make(names, values) # :nodoc:
      tuple = allocate
      tuple.instance_exec do
        @names = names
        @values = values
      end
      tuple
    end

    def fetch(key, *default)
      index = key.is_a?(::Integer) ? key : @names.index(key)
      index += @values.size if index&.negative?
      return @values[index] if index&.between?(0, @values.size - 1)
      return yield(key) if block_given?
      return default.first unless default.empty?
      raise IndexError, "index #{key} out of range" if key.is_a?(::Integer)

      raise KeyError, "column not found"
    end

    def [](key) = fetch(key, nil)

    def each
      return enum_for(:each) { length } unless block_given?

      @names.each_with_index { |name, i| yield name, @values[i] }
      self
    end

    def each_value(&block)
      return enum_for(:each_value) { length } unless block

      @values.each(&block)
      self
    end

    def values = @values.dup
    def length = @values.size
    alias size length
    def index(name) = @names.index(name)

    private

    def field_map = @names.each_with_index.to_h
    def field_names = @names
    def marshal_dump = [@names, @values]

    def marshal_load(data)
      @names, @values = data
    end
  end

  # ---- connections ----

  class Connection
    include Constants

    # The connections that have a notice block, by the address of libpq. The
    # closures that libpq calls are made once, as each stays for the run.
    NOTICES = {} # :nodoc:
    private_constant :NOTICES

    class << self
      def escape_string(string)
        raise ArgumentError, "string contains null byte" if string.include?("\0")

        # with no connection, libpq goes by what the server of the last
        # connection said of a backslash (PQescapeString), so libpq answers
        bytes = string.b
        buffer = LibPQ.calloc(bytes.bytesize * 2 + 1)
        begin
          length = LibPQ.PQescapeString(buffer, bytes, bytes.bytesize)
          LibPQ.read_bytes(buffer, length).force_encoding(string.encoding)
        ensure
          LibPQ.free(buffer)
        end
      end
      alias escape escape_string

      def escape_bytea(string)
        bytes = string.b
        out = ::String.new(encoding: Encoding::BINARY)
        bytes.each_byte do |byte|
          case byte
          when 0x27 then out << "''"
          when 0x5c then out << "\\\\"
          when 0x20..0x7e then out << byte
          else out << format("\\%03o", byte)
          end
        end
        out
      end

      def unescape_bytea(string)
        return [string[2..].delete(" \n\t")].pack("H*") if string.start_with?("\\x")

        string.b.gsub(/\\(?:([0-3][0-7][0-7])|(.))/mn) { $1 ? $1.oct.chr : $2 }
      end

      def quote_ident(name) = TextEncoder::Identifier.new.encode(name)

      def encrypt_password(password, username)
        require "digest/md5"
        "md5#{Digest::MD5.hexdigest(password + username)}"
      end

      def connect_start(*args) = __open(:PQconnectStart, *args)

      def sync_connect(*args)
        connection = __open(:PQconnectdb, *args)
        if connection.status != CONNECTION_OK
          message = connection.error_message
          connection.finish
          raise ConnectionBad.new(message, connection: connection)
        end
        connection.set_default_encoding
        return connection unless block_given?

        begin
          yield connection
        ensure
          connection.finish unless connection.finished?
        end
      end

      def sync_ping(*args) = LibPQ.PQping(parse_connect_args(*args))
      def conndefaults = LibPQ.conninfo(LibPQ.PQconndefaults())

      def conninfo_parse(string)
        message = LibPQ.calloc(8)
        list = LibPQ.PQconninfoParse(string, message)
        if list == 0
          text = LibPQ.get_int(message, LibPQ::INT64)
          error = LibPQ.text(text)
          LibPQ.PQfreemem(text)
          raise Error, error
        end
        LibPQ.conninfo(list)
      ensure
        LibPQ.free(message)
      end

      def __open(function, *args) # :nodoc:
        connection = allocate
        connection.__send__(:open, LibPQ.public_send(function, parse_connect_args(*args)))
        connection
      end
    end

    def connect_poll = poll(:PQconnectPoll)

    def finish
      address = handle
      NOTICES.delete(address)
      LibPQ.PQfinish(address)
      @handle = @socket_io = nil
    end
    alias close finish

    def finished? = @handle.nil?

    def sync_reset
      LibPQ.PQreset(handle)
      @socket_io = nil
      self
    end

    def reset_start
      @socket_io = nil
      raise UnableToSend.new("reset has failed", connection: self) if LibPQ.PQresetStart(handle) == 0

      nil
    end

    def reset_poll = poll(:PQresetPoll)

    { db: :PQdb, user: :PQuser, pass: :PQpass, host: :PQhost, hostaddr: :PQhostaddr, options: :PQoptions }
      .each { |name, function| define_method(name) { LibPQ.public_send(function, handle) } }

    def port
      port = LibPQ.PQport(handle)
      port.empty? ? DEF_PGPORT : port.to_i
    end

    def tty = ""
    def conninfo = LibPQ.conninfo(LibPQ.PQconninfo(handle))
    def status = LibPQ.PQstatus(handle)
    def transaction_status = LibPQ.PQtransactionStatus(handle)
    def parameter_status(name) = LibPQ.text(LibPQ.PQparameterStatus(handle, name.to_s))
    def protocol_version = LibPQ.PQprotocolVersion(handle)

    def server_version
      version = LibPQ.PQserverVersion(handle)
      raise ConnectionBad.new("PQserverVersion() can't get server version", connection: self) if version == 0

      version
    end

    def error_message = LibPQ.PQerrorMessage(handle)

    def socket
      descriptor = LibPQ.PQsocket(handle)
      raise ConnectionBad.new("PQsocket() can't get socket descriptor", connection: self) if descriptor < 0

      descriptor
    end

    # The IO of the socket, which libpq closes
    def socket_io
      descriptor = socket
      return @socket_io if @socket_io && @socket_descriptor == descriptor

      @socket_descriptor = descriptor
      @socket_io = BasicSocket.for_fd(descriptor)
      @socket_io.autoclose = false
      @socket_io
    end

    def backend_pid = LibPQ.PQbackendPID(handle)
    def connection_needs_password = LibPQ.PQconnectionNeedsPassword(handle) != 0
    def connection_used_password = LibPQ.PQconnectionUsedPassword(handle) != 0
    def ssl_in_use? = LibPQ.PQsslInUse(handle) != 0
    def ssl_attribute(name) = LibPQ.text(LibPQ.PQsslAttribute(handle, name))
    def ssl_attribute_names = %w[library key_bits cipher compression protocol]

    # ---- queries: the async methods let the other threads run ----

    def exec(sql, params = nil, *rest, &block)
      return exec_params(sql, params, *rest, &block) unless params.nil?

      run(block) { send_query(sql) }
    end
    alias async_exec exec
    alias async_query exec
    alias sync_exec exec

    def exec_params(sql, params, result_format = nil, type_map = nil, &block)
      run(block) { send_query_params(sql, params, result_format, type_map) }
    end
    alias async_exec_params exec_params
    alias sync_exec_params exec_params

    def prepare(name, sql, types = nil, &block) = run(block) { send_prepare(name, sql, types) }
    alias async_prepare prepare
    alias sync_prepare prepare

    def exec_prepared(name, params = [], result_format = nil, type_map = nil, &block)
      run(block) { send_query_prepared(name, params, result_format, type_map) }
    end
    alias async_exec_prepared exec_prepared
    alias sync_exec_prepared exec_prepared

    def describe_prepared(name, &block) = run(block) { send_describe_prepared(name) }
    alias async_describe_prepared describe_prepared
    alias sync_describe_prepared describe_prepared

    def describe_portal(name, &block) = run(block) { send_describe_portal(name) }
    alias async_describe_portal describe_portal
    alias sync_describe_portal describe_portal

    # The close of a statement or a portal came with libpq 17
    if LibPQ.PQlibVersion >= 170_000
      def close_prepared(name, &block) = run(block) { sent(LibPQ.PQsendClosePrepared(handle, name.to_s), :PQsendClosePrepared) }
      alias async_close_prepared close_prepared
      alias sync_close_prepared close_prepared

      def close_portal(name, &block) = run(block) { sent(LibPQ.PQsendClosePortal(handle, name.to_s), :PQsendClosePortal) }
      alias async_close_portal close_portal
      alias sync_close_portal close_portal
    end

    def send_query(sql, params = nil, *rest)
      return send_query_params(sql, params, *rest) unless params.nil?

      sent LibPQ.PQsendQuery(handle, query_text(sql)), :PQsendQuery
    end

    def send_query_params(sql, params, result_format = nil, type_map = nil)
      with_params(params, type_map) do |count, types, values, lengths, formats|
        sent LibPQ.PQsendQueryParams(handle, query_text(sql), count, types, values, lengths, formats,
                                     result_format.to_i), :PQsendQueryParams
      end
    end

    def send_prepare(name, sql, types = nil)
      types ||= []
      address = LibPQ.calloc([types.size, 1].max * 4)
      types.each_with_index { |oid, i| LibPQ.put_int(address + i * 4, LibPQ::INT32, signed(oid.to_i)) }
      sent LibPQ.PQsendPrepare(handle, query_text(name), query_text(sql), types.size, address), :PQsendPrepare
    ensure
      LibPQ.free(address) if address
    end

    def send_query_prepared(name, params = [], result_format = nil, type_map = nil)
      with_params(params || [], type_map) do |count, _types, values, lengths, formats|
        sent LibPQ.PQsendQueryPrepared(handle, query_text(name), count, values, lengths, formats, result_format.to_i),
             :PQsendQueryPrepared
      end
    end

    def send_describe_prepared(name) = sent(LibPQ.PQsendDescribePrepared(handle, name.to_s), :PQsendDescribePrepared)
    def send_describe_portal(name) = sent(LibPQ.PQsendDescribePortal(handle, name.to_s), :PQsendDescribePortal)

    def set_single_row_mode
      raise Error.new(error_message, connection: self) if LibPQ.PQsetSingleRowMode(handle) == 0

      self
    end

    def sync_get_result
      address = LibPQ.PQgetResult(handle)
      return if address == 0

      result = Result.__take(address, self)
      return result unless block_given?

      yield result
    end

    def get_last_result
      last = nil
      loop do
        wait_readable { LibPQ.PQisBusy(handle) == 0 }
        address = LibPQ.PQgetResult(handle)
        break if address == 0

        last&.clear
        last = Result.__take(address, self)
        break if [PGRES_COPY_OUT, PGRES_COPY_IN, PGRES_COPY_BOTH].include?(last.result_status)
      end
      last&.check
    end
    alias async_get_last_result get_last_result
    alias sync_get_last_result get_last_result

    def discard_results
      return if [PQTRANS_IDLE, PQTRANS_INTRANS, PQTRANS_INERROR].include?(transaction_status)

      loop do
        wait_readable { LibPQ.PQisBusy(handle) == 0 }
        address = LibPQ.PQgetResult(handle)
        break if address == 0

        status = LibPQ.PQresultStatus(address)
        LibPQ.PQclear(address)
        sync_put_copy_end("COPY terminated by new query or discard_results") if status == PGRES_COPY_IN
        if status == PGRES_COPY_OUT
          # the rows as libpq hands them: a decoder may answer nil or false
          while (data = __copy_row(true)) || data == false
            wait_input(nil) if data == false
          end
        end
      end
      true
    rescue ConnectionBad
      false
    end

    def consume_input
      return if LibPQ.PQconsumeInput(handle) != 0

      message = error_message
      @socket_io = nil
      raise ConnectionBad.new("PQconsumeInput() #{message}", connection: self)
    end

    def is_busy = LibPQ.PQisBusy(handle) != 0

    def block(timeout = nil) = wait_readable(timeout) { LibPQ.PQisBusy(handle) == 0 } ? true : false

    def sync_setnonblocking(state)
      raise Error.new(error_message, connection: self) if LibPQ.PQsetnonblocking(handle, state ? 1 : 0) == -1

      nil
    end

    def sync_isnonblocking = LibPQ.PQisnonblocking(handle) != 0

    def sync_flush
      case LibPQ.PQflush(handle)
      when 0 then true
      when 1 then false
      else raise Error.new(error_message, connection: self)
      end
    end

    def flush = __flush(nil)
    alias async_flush flush

    # false when the time of `limit` (of the monotonic clock) comes first
    private def __flush(limit)
      until sync_flush
        left = limit && limit - Process.clock_gettime(Process::CLOCK_MONOTONIC)
        return false if left && left <= 0

        events = socket_io.wait(IO::READABLE | IO::WRITABLE, left)
        next unless events

        consume_input if events.is_a?(::Integer) ? events & IO::READABLE != 0 : socket_io.wait_readable(0)
      end
      true
    end

    # ---- notifications and notices ----

    def notifies
      address = LibPQ.PQnotifies(handle)
      return if address == 0

      name = LibPQ.text(LibPQ.get_int(address, LibPQ::INT64), external_encoding)
      pid = LibPQ.get_int(address + 8, LibPQ::INT32)
      extra = LibPQ.text(LibPQ.get_int(address + 16, LibPQ::INT64), external_encoding)
      LibPQ.PQfreemem(address)
      { relname: name, be_pid: pid, extra: extra }
    end

    def wait_for_notify(timeout = nil)
      found = nil
      wait_readable(timeout) { found = notifies }
      return unless found

      extra = found[:extra]
      yield found[:relname], found[:be_pid], (extra unless extra.empty?) if block_given?
      found[:relname]
    end
    alias notifies_wait wait_for_notify

    def set_notice_receiver(&block) = set_notice(:receiver, block)
    def set_notice_processor(&block) = set_notice(:processor, block)

    def self.__notice(kind, address, value) # :nodoc:
      connection, blocks = NOTICES[address]
      block = blocks && blocks[kind]
      return unless block

      block.call(kind == :receiver ? Result.__take(value, connection, false) : value)
    rescue Exception => e
      # no exception goes through the frames of libpq
      warn "#{e.message} (#{e.class}) in a notice block of PG::Connection"
    end

    # ---- COPY ----

    def sync_put_copy_data(buffer, encoder = nil)
      encoder ||= encoder_for_put_copy_data
      buffer = encoder.encode(buffer) if encoder
      case LibPQ.PQputCopyData(handle, buffer, buffer.bytesize)
      when 1 then true
      when 0 then false
      else raise Error.new(error_message, connection: self)
      end
    end

    def sync_put_copy_end(message = nil)
      address = message ? c_string(message) : 0
      case LibPQ.PQputCopyEnd(handle, address)
      when 1 then true
      when 0 then false
      else raise Error.new(error_message, connection: self)
      end
    ensure
      LibPQ.free(address) if message
    end

    def sync_get_copy_data(async = false, decoder = nil)
      data = __copy_row(async)
      return data unless data

      decoder ||= decoder_for_get_copy_data
      decoder ? decoder.decode(data.force_encoding(external_encoding)) : data
    end

    # A row of COPY as its bytes: nil at the end, false when none is ready
    private def __copy_row(async)
      pointer = LibPQ.calloc(8)
      length = LibPQ.PQgetCopyData(handle, pointer, async ? 1 : 0)
      return if length == -1
      return false if length == 0
      raise Error.new(error_message, connection: self) if length < 0

      buffer = LibPQ.get_int(pointer, LibPQ::INT64)
      data = LibPQ.read_bytes(buffer, length)
      LibPQ.PQfreemem(buffer)
      data
    ensure
      LibPQ.free(pointer)
    end

    # ---- pipeline mode ----

    def pipeline_status = LibPQ.PQpipelineStatus(handle)
    def enter_pipeline_mode = pipeline(:PQenterPipelineMode)
    def exit_pipeline_mode = pipeline(:PQexitPipelineMode)
    def sync_pipeline_sync = pipeline(:PQpipelineSync)
    def send_pipeline_sync = pipeline(:PQpipelineSync)
    def send_flush_request = pipeline(:PQsendFlushRequest)

    # ---- escaping ----

    def escape_string(string)
      raise ArgumentError, "string contains null byte" if string.include?("\0")

      # the server says if a backslash of a literal is one (PQescapeStringConn)
      escaped = string.gsub("'", "''")
      escaped = escaped.gsub("\\") { "\\\\" } if parameter_status("standard_conforming_strings") == "off"
      raise Error.new("incomplete multibyte character", connection: self) unless escaped.valid_encoding?

      escaped.encoding == external_encoding ? escaped : escaped.encode(external_encoding)
    end
    alias escape escape_string

    def escape_literal(string)
      raise ArgumentError, "string contains null byte" if string.include?("\0")

      quoted = "'#{string.gsub("'", "''")}'"
      string.include?("\\") ? " E#{quoted.gsub("\\") { "\\\\" }}" : quoted
    end

    def escape_identifier(string) = TextEncoder::Identifier.new.encode(string.to_s)
    def quote_ident(name) = TextEncoder::Identifier.new.encode(name)
    def escape_bytea(string) = "\\x#{string.unpack1("H*")}"
    def unescape_bytea(string) = self.class.unescape_bytea(string)

    def sync_encrypt_password(password, username, algorithm = nil)
      address = LibPQ.PQencryptPasswordConn(handle, password, username, algorithm || "scram-sha-256")
      raise Error.new(error_message, connection: self) if address == 0

      text = LibPQ.text(address)
      LibPQ.PQfreemem(address)
      text
    end

    # ---- settings ----

    def set_error_verbosity(verbosity) = LibPQ.PQsetErrorVerbosity(handle, verbosity)
    def set_error_context_visibility(context) = LibPQ.PQsetErrorContextVisibility(handle, context)
    def get_client_encoding = LibPQ.pg_encoding_to_char(LibPQ.PQclientEncoding(handle))

    def set_client_encoding(name)
      raise TypeError, "wrong argument type #{name.class} (expected String)" unless name.is_a?(::String)

      exec("SET client_encoding TO #{quote_ident(name)}") if get_client_encoding != name
      @external_encoding = nil
      nil
    end
    alias async_set_client_encoding set_client_encoding
    alias sync_set_client_encoding set_client_encoding
    alias client_encoding= set_client_encoding

    def external_encoding = @external_encoding ||= LibPQ.encoding(get_client_encoding)
    def internal_encoding = external_encoding

    def internal_encoding=(encoding)
      if encoding.nil?
        set_client_encoding("SQL_ASCII")
      else
        encoding = Encoding.find(encoding.to_s)
        set_client_encoding(LibPQ::ENCODINGS.key(encoding) || encoding.name)
      end
    end

    def set_default_encoding
      encoding = Encoding.default_internal
      return unless encoding

      self.internal_encoding = encoding
      encoding
    end

    def type_map_for_queries = @type_map_for_queries ||= TypeMapAllStrings.new
    def type_map_for_results = @type_map_for_results ||= TypeMapAllStrings.new

    %i[queries results].each do |use|
      define_method(:"type_map_for_#{use}=") do |map|
        raise TypeError, "wrong argument type #{map.class} (expected kind of PG::TypeMap)" unless map.is_a?(TypeMap)

        instance_variable_set(:"@type_map_for_#{use}", map)
      end
    end

    attr_reader :encoder_for_put_copy_data, :decoder_for_get_copy_data

    def encoder_for_put_copy_data=(coder)
      raise TypeError, "wrong argument type #{coder.class} (expected PG::Coder)" unless coder.nil? || coder.is_a?(Coder)

      @encoder_for_put_copy_data = coder
    end

    def decoder_for_get_copy_data=(coder)
      raise TypeError, "wrong argument type #{coder.class} (expected PG::Coder)" unless coder.nil? || coder.is_a?(Coder)

      @decoder_for_get_copy_data = coder
    end

    def field_name_type = @field_name_type || :string

    def field_name_type=(type)
      raise ArgumentError, "invalid argument #{type.inspect}" unless [:string, :symbol, :static_symbol].include?(type)

      @field_name_type = type
    end

    def make_empty_pgresult(status) = Result.__take(LibPQ.PQmakeEmptyPGresult(handle, status), self)

    def trace(_stream) = raise(NotImplementedError, "PG::Connection#trace")
    def untrace = nil

    %i[lo_creat lo_create lo_import lo_export lo_open lo_write lo_read lo_lseek lo_tell lo_truncate lo_close
       lo_unlink].each do |name|
      define_method(name) { |*| raise NotImplementedError, "PG::Connection##{name}: large objects" }
    end

    def __handle = handle # :nodoc:

    private

    def open(address)
      raise UnableToSend, "PQconnectStart() unable to allocate PGconn structure" if address == 0

      @handle = address
      @calls_to_put_copy_data = 0
    end

    def handle = @handle || raise(ConnectionBad.new("connection is closed", connection: self))

    def poll(function)
      result = LibPQ.public_send(function, handle)
      # the next poll can have another socket (a next host, or a retry without SSL)
      @socket_io = nil
      result
    end

    def reset_start2(conninfo)
      # the old connection goes, and the object takes the new one
      blocks = NOTICES.delete(handle)
      LibPQ.PQfinish(handle)
      @socket_io = nil
      @external_encoding = nil
      open(LibPQ.PQconnectStart(conninfo))
      blocks[1].each { |kind, block| set_notice(kind, block) } if blocks
      nil
    end

    def flush_data=(state)
      @flush_data = state
    end

    # Runs a query that the block sends, with the last result
    def run(block)
      discard_results
      yield
      result = get_last_result
      return result unless block

      begin
        block.call(result)
      ensure
        result&.clear
      end
    end

    def sent(status, function)
      raise UnableToSend.new("#{function} #{error_message}", connection: self) if status == 0

      flush if @flush_data
      nil
    end

    def pipeline(function)
      raise Error.new(error_message, connection: self) if LibPQ.public_send(function, handle) == 0

      nil
    end

    # Waits until the block answers, with the data that arrives; nil at the timeout
    def wait_readable(timeout = nil)
      limit = timeout && Process.clock_gettime(Process::CLOCK_MONOTONIC) + timeout
      until (found = yield)
        return unless __flush(limit)
        break if (found = yield)

        left = limit && limit - Process.clock_gettime(Process::CLOCK_MONOTONIC)
        return if left && left < 0
        return unless wait_input(left)
      end
      found
    end

    def wait_input(timeout)
      return false unless socket_io.wait_readable(timeout)

      consume_input
      true
    end

    def set_notice(kind, block)
      _, blocks = NOTICES[handle] ||= [self, {}]
      previous = blocks[kind]
      blocks[kind] = block
      if kind == :receiver
        receiver = (@@receiver ||= proc { |address, result| Connection.__notice(:receiver, address, result) }) if block
        @default_receiver ||= LibPQ.PQsetNoticeReceiver(handle, receiver, handle)
        LibPQ.PQsetNoticeReceiver(handle, receiver, handle) if block
      elsif block
        LibPQ.PQsetNoticeProcessor(handle, @@processor ||= proc { |address, text| Connection.__notice(:processor, address, text) }, handle)
      end
      previous
    end

    # The text of a query, in the encoding of the client and with no NUL
    def query_text(text)
      text = text.to_str
      raise ArgumentError, "string contains null byte" if text.include?("\0")

      encoding = external_encoding
      return text if text.encoding == encoding || text.ascii_only? || encoding == Encoding::BINARY || text.encoding == Encoding::BINARY

      text.encode(encoding)
    end

    def signed(oid) = oid > 0x7fffffff ? oid - (1 << 32) : oid

    def c_string(text)
      address = LibPQ.calloc(text.bytesize + 1)
      LibPQ.write_bytes(address, text, 0, text.bytesize)
      address
    end

    # Yields the count and the C arrays of the parameters: the types, the
    # values, the lengths and the formats, in one block of memory
    def with_params(params, type_map)
      raise TypeError, "wrong argument type #{params.class} (expected Array)" unless params.is_a?(::Array)

      map = type_map || type_map_for_queries
      map.__fit_to_query(params)
      count = params.size
      return yield(0, 0, 0, 0, 0) if count == 0

      types = []
      formats = []
      texts = params.each_with_index.map do |value, i|
        coder = map.__encoder(value, i)
        if coder
          # nil keeps the type and the format of its coder, and is sent as NULL
          types << coder.oid
          formats << coder.format
          text = value.nil? ? nil : coder.encode(value)
        else
          if value.is_a?(Hash)
            types << value[:type].to_i
            formats << value[:format].to_i
            value = value[:value]
          else
            types << 0
            formats << 0
          end
          text = value.nil? ? nil : value.to_s
        end
        formats.last == 0 && text ? query_text(text) : text
      end

      arrays = count * 20
      memory = LibPQ.calloc(arrays + texts.sum { |text| text ? text.bytesize + 1 : 0 })
      at = memory + arrays
      texts.each_with_index do |text, i|
        LibPQ.put_int(memory + count * 8 + i * 4, LibPQ::INT32, signed(types[i]))
        LibPQ.put_int(memory + count * 16 + i * 4, LibPQ::INT32, formats[i])
        next unless text

        LibPQ.put_int(memory + i * 8, LibPQ::INT64, at)
        LibPQ.put_int(memory + count * 12 + i * 4, LibPQ::INT32, text.bytesize)
        LibPQ.write_bytes(at, text, 0, text.bytesize)
        at += text.bytesize + 1
      end
      yield count, memory + count * 8, memory, memory + count * 12, memory + count * 16
    ensure
      LibPQ.free(memory) if memory
    end
  end

  # The cancel of libpq before version 17: the request is sent and answered in
  # #start, and #poll has nothing more to do.
  class CancelConnection
    include Constants

    def initialize(connection)
      @connection = connection
      @status = CONNECTION_ALLOCATED
      @cancel = LibPQ.PQgetCancel(connection.__handle)
    end

    def sync_cancel
      start
      nil
    ensure
      finish
    end

    def start
      @cancel ||= LibPQ.PQgetCancel(@connection.__handle)   # (again after a poll that let it go)
      raise ConnectionBad, "PQgetCancel failed" if @cancel.nil? || @cancel == 0

      message = LibPQ.calloc(256)
      if LibPQ.PQcancel(@cancel, message, 256) == 0
        @status = CONNECTION_BAD
        @error_message = LibPQ.text(message)
        raise ConnectionBad, @error_message
      end
      @status = CONNECTION_OK
      nil
    ensure
      LibPQ.free(message) if message
    end

    # the cancel is over once it was sent, and so is the need for its handle
    def poll
      finish unless @status == CONNECTION_ALLOCATED
      @status == CONNECTION_OK ? PGRES_POLLING_OK : PGRES_POLLING_FAILED
    end
    def status = @status
    def socket_io = @connection.socket_io
    def error_message = @error_message || ""
    def reset = @status = CONNECTION_ALLOCATED

    def finish
      LibPQ.PQfreeCancel(@cancel) if @cancel && @cancel != 0
      @cancel = nil
    end
  end

  private_constant :LibPQ, :Encode, :Decode
end
