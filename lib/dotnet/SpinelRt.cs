// SpinelRt: the runtime the C# Spinel back end (spinel --emit-cs) links against.
// Most of Ruby's core is already in .NET (GC, exceptions, generics, BigInteger);
// this file is the semantics layer: Ruby's integer division, float printing,
// truthiness, mutable strings, insertion-ordered hashes, and the dynamic
// helpers a value the analysis could not type (object) goes through.
using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;

namespace SpinelRt {

public class RubyError : Exception {
  public string RubyClass;
  public RubyError(string msg, string cls = "RuntimeError") : base(msg) { RubyClass = cls; }
}

public abstract class RObject {
  public virtual string ClassName => "Object";
  public override string ToString() => "#<" + ClassName + ">";
  // the dynamic side: a poly receiver's method call (Rt.Send) lands here
  public virtual object Send(string name, object[] args) {
    throw new RubyError($"undefined method '{name}' for an instance of {ClassName}", "NoMethodError");
  }
}

public sealed class RNonLocalReturn : Exception {
  public readonly object Frame, Value;
  public RNonLocalReturn(object f, object v) { Frame = f; Value = v; }
}

public sealed class Main : RObject { public override string ClassName => "Object"; public override string ToString() => "main"; }

// The storage of an RStr: one flat char array (StringBuilder's chunk list
// makes indexing O(chunks), which a byte loop over a long String pays per read).
public sealed class CharBuf {
  public char[] A; public int Length;
  public CharBuf(int cap = 16) { A = new char[Math.Max(cap, 4)]; }
  public CharBuf(string s) { A = new char[Math.Max(s.Length, 4)]; s.CopyTo(0, A, 0, s.Length); Length = s.Length; }
  public CharBuf(StringBuilder sb) : this(sb.ToString()) { }
  void Grow(int need) { if (need > A.Length) Array.Resize(ref A, Math.Max(need, A.Length * 2)); }
  public char this[int i] { get => (uint)i < (uint)Length ? A[i] : throw new IndexOutOfRangeException(); set { if ((uint)i >= (uint)Length) throw new IndexOutOfRangeException(); A[i] = value; } }
  public char this[Index i] => this[i.GetOffset(Length)];
  public CharBuf Append(char c) { Grow(Length + 1); A[Length++] = c; return this; }
  public CharBuf Append(string s) { Grow(Length + s.Length); s.CopyTo(0, A, Length, s.Length); Length += s.Length; return this; }
  public CharBuf Append(CharBuf b) { Grow(Length + b.Length); Array.Copy(b.A, 0, A, Length, b.Length); Length += b.Length; return this; }
  public CharBuf Append(StringBuilder b) => Append(b.ToString());
  public ReadOnlySpan<char> Span => new ReadOnlySpan<char>(A, 0, Length);
  public bool Equals(CharBuf o) => Span.SequenceEqual(o.Span);
  public override string ToString() => new string(A, 0, Length);
  public string ToString(int start, int len) => new string(A, start, len);
}

// A Ruby String: mutable, compared by content.
public sealed class RStr : IComparable<RStr>, IEquatable<RStr> {
  public CharBuf B;
  public static RStr Empty => new RStr("");
  public RStr(string s) { B = new CharBuf(s); }
  public RStr(StringBuilder b) { B = new CharBuf(b); }
  public RStr(CharBuf b) { B = b; }
  public override string ToString() => B.ToString();
  public static implicit operator RStr(string s) => new RStr(s);
  public bool Equals(RStr o) {
    if (o is null) return false;
    if (B.Length != o.B.Length) return false;
    return B.Equals(o.B);
  }
  public override bool Equals(object o) => o is RStr r && Equals(r);
  public override int GetHashCode() {
    int h = unchecked((int)2166136261);
    var a = B.A; int n = B.Length;
    for (int i = 0; i < n; i++) h = unchecked((h ^ a[i]) * 16777619);
    return h;
  }
  public int CompareTo(RStr o) => B.Span.SequenceCompareTo(o.B.Span);
  public static RStr Concat(RStr a, RStr b) { var s = new CharBuf(a.B.Length + b.B.Length); s.Append(a.B); s.Append(b.B); return new RStr(s); }
  public static RStr Build(params object[] parts) {
    var s = new CharBuf();
    foreach (var p in parts) { if (p is RStr r) s.Append(r.B); else s.Append(Rt.ToS(p).B); }
    return new RStr(s);
  }
  public RStr Append(RStr o) { B.Append(o.B); return this; }
  public RStr Append(long cp) { B.Append(char.ConvertFromUtf32((int)cp)); return this; }
  public long Length() => B.Length;
  public long Bytesize() => Encoding.UTF8.GetByteCount(ToString());
  public RStr Self() => this;
  public RStr Dup() => new RStr(new CharBuf(B.Length).Append(B));
  public bool IsEmpty() => B.Length == 0;
  public long ToI() {
    var s = ToString().TrimStart(); int i = 0; bool neg = false;
    if (i < s.Length && (s[i] == '-' || s[i] == '+')) { neg = s[i] == '-'; i++; }
    long v = 0;
    for (; i < s.Length; i++) { char c = s[i]; if (c == '_') continue; if (c < '0' || c > '9') break; v = v * 10 + (c - '0'); }
    return neg ? -v : v;
  }
  public double ToF() {
    var s = ToString().Trim(); int e = 0;
    while (e < s.Length && ("0123456789+-.eE_".IndexOf(s[e]) >= 0)) e++;
    double d; return double.TryParse(s.Substring(0, e).Replace("_", ""), NumberStyles.Float, CultureInfo.InvariantCulture, out d) ? d : 0.0;
  }
  public RSym ToSym() => RSym.Of(ToString());
  public RStr Upcase() => new RStr(ToString().ToUpperInvariant());
  public RStr Downcase() => new RStr(ToString().ToLowerInvariant());
  public RStr Capitalize() { var s = ToString(); return s.Length == 0 ? new RStr("") : new RStr(char.ToUpperInvariant(s[0]) + s.Substring(1).ToLowerInvariant()); }
  public RStr Reverse() { var a = ToString().ToCharArray(); Array.Reverse(a); return new RStr(new string(a)); }
  public RStr Strip() => new RStr(ToString().Trim(' ', '\t', '\n', '\r', '\f', '\v', '\0'));
  public RStr Lstrip() => new RStr(ToString().TrimStart(' ', '\t', '\n', '\r', '\f', '\v', '\0'));
  public RStr Rstrip() => new RStr(ToString().TrimEnd(' ', '\t', '\n', '\r', '\f', '\v', '\0'));
  public RStr Chomp() { var s = ToString(); if (s.EndsWith("\r\n")) s = s[..^2]; else if (s.EndsWith("\n") || s.EndsWith("\r")) s = s[..^1]; return new RStr(s); }
  public RStr Chop() { var s = ToString(); return new RStr(s.Length > 0 ? s[..^1] : s); }
  public RStr UpcaseBang() { var u = Upcase(); bool ch = !u.Equals(this); B = u.B; return ch ? this : null; }
  public RStr DowncaseBang() { var u = Downcase(); bool ch = !u.Equals(this); B = u.B; return ch ? this : null; }
  public RStr StripBang() { var u = Strip(); bool ch = !u.Equals(this); B = u.B; return ch ? this : null; }
  public RStr ChompBang() { var u = Chomp(); bool ch = !u.Equals(this); B = u.B; return ch ? this : null; }
  public RStr Succ() { var s = ToString().ToCharArray(); int i = s.Length - 1; while (i >= 0) { if (s[i] == 'z') { s[i] = 'a'; i--; } else if (s[i] == 'Z') { s[i] = 'A'; i--; } else if (s[i] == '9') { s[i] = '0'; i--; } else { s[i]++; break; } } return new RStr(new string(s)); }
  public List<RStr> Chars() { var l = new List<RStr>(B.Length); foreach (var ch in ToString()) l.Add(new RStr(ch.ToString())); return l; }
  public List<long> Bytes() { var l = new List<long>(); foreach (var b in Encoding.UTF8.GetBytes(ToString())) l.Add(b); return l; }
  public long Ord() => B.Length > 0 ? B[0] : throw new RubyError("empty string", "ArgumentError");
  public long HashCode() => GetHashCode();
  // bytes: a char below 256 (or a raw byte escaped as U+DC80..U+DCFF) is one byte
  static long ByteOf(char c) => c >= 0xDC80 && c <= 0xDCFF ? c - 0xDC00 : c;
  public long? Getbyte(long i) { if (i < 0) i += B.Length; return i < 0 || i >= B.Length ? null : ByteOf(B[(int)i]); }
  public long Setbyte(long i, long v) { if (i < 0) i += B.Length; v &= 0xff; B[(int)i] = (char)(v < 128 ? v : 0xDC00 + v); return v; }
  public long ByteSum() { long s = 0; for (int i = 0; i < B.Length; i++) s += ByteOf(B[i]); return s & 0xffff; }
  public long? Index(RStr o, long start) { var s = ToString(); if (start < 0) start += s.Length; if (start < 0 || start > s.Length) return null; int i = s.IndexOf(o.ToString(), (int)start, StringComparison.Ordinal); return i < 0 ? null : i; }
  public RStr Inspect() {
    var s = new StringBuilder("\"");
    foreach (var ch in ToString()) {
      switch (ch) {
        case '"': s.Append("\\\""); break; case '\\': s.Append("\\\\"); break;
        case '\n': s.Append("\\n"); break; case '\t': s.Append("\\t"); break; case '\r': s.Append("\\r"); break;
        case '\x1b': s.Append("\\e"); break; case '#': s.Append('#'); break;
        default: if (ch < 0x20) s.Append("\\x" + ((int)ch).ToString("X2")); else s.Append(ch); break;
      }
    }
    return new RStr(s.Append('"'));
  }
  public List<RStr> Split() {
    var l = new List<RStr>();
    foreach (var p in ToString().Split((char[])null, StringSplitOptions.RemoveEmptyEntries)) l.Add(new RStr(p));
    return l;
  }
  public List<RStr> Split(RStr sep) {
    var l = new List<RStr>();
    var s = ToString(); var d = sep.ToString();
    if (d == " ") return Split();
    var parts = d.Length == 0 ? Array.ConvertAll(s.ToCharArray(), c => c.ToString()) : s.Split(d);
    foreach (var p in parts) l.Add(new RStr(p));
    while (l.Count > 0 && l[^1].B.Length == 0) l.RemoveAt(l.Count - 1);
    return l;
  }
  public List<RStr> Lines() { var l = new List<RStr>(); var s = ToString(); int st = 0; for (int i = 0; i < s.Length; i++) if (s[i] == '\n') { l.Add(new RStr(s.Substring(st, i - st + 1))); st = i + 1; } if (st < s.Length) l.Add(new RStr(s.Substring(st))); return l; }
  public bool Include(RStr o) => ToString().Contains(o.ToString(), StringComparison.Ordinal);
  public bool StartWith(RStr o) => ToString().StartsWith(o.ToString(), StringComparison.Ordinal);
  public bool EndWith(RStr o) => ToString().EndsWith(o.ToString(), StringComparison.Ordinal);
  public long? Index(RStr o) { int i = ToString().IndexOf(o.ToString(), StringComparison.Ordinal); return i < 0 ? null : i; }
  public RStr Center(long w, RStr pad = null) { var s = ToString(); int n = (int)w - s.Length; if (n <= 0) return Dup(); int l = n / 2; var p = pad?.ToString() ?? " "; return new RStr(Rep(p, l) + s + Rep(p, n - l)); }
  public RStr Ljust(long w, RStr pad = null) { var s = ToString(); int n = (int)w - s.Length; return n <= 0 ? Dup() : new RStr(s + Rep(pad?.ToString() ?? " ", n)); }
  public RStr Rjust(long w, RStr pad = null) { var s = ToString(); int n = (int)w - s.Length; return n <= 0 ? Dup() : new RStr(Rep(pad?.ToString() ?? " ", n) + s); }
  static string Rep(string p, int n) { var sb = new StringBuilder(); while (sb.Length < n) sb.Append(p); return sb.ToString(0, n); }
  public long Count(RStr set) { var cs = set.ToString(); long n = 0; foreach (var ch in ToString()) if (cs.IndexOf(ch) >= 0) n++; return n; }
  public RStr Delete(RStr set) { var cs = set.ToString(); var sb = new StringBuilder(); foreach (var ch in ToString()) if (cs.IndexOf(ch) < 0) sb.Append(ch); return new RStr(sb); }
  public RStr Squeeze() { var sb = new StringBuilder(); foreach (var ch in ToString()) if (sb.Length == 0 || sb[^1] != ch) sb.Append(ch); return new RStr(sb); }
  public RStr Times(long n) { var sb = new CharBuf((int)Math.Min(int.MaxValue / 2, B.Length * Math.Max(n, 0))); for (long i = 0; i < n; i++) sb.Append(B); return new RStr(sb); }
  public RStr At(long i) { int n = B.Length; if (i < 0) i += n; if (i < 0 || i >= n) return null; return new RStr(B[(int)i].ToString()); }
  public RStr Slice(long st, long len) { int n = B.Length; if (st < 0) st += n; if (st < 0 || st > n || len < 0) return null; len = Math.Min(len, n - st); return new RStr(B.ToString((int)st, (int)len)); }
  public RStr Slice(RRange r) { int n = B.Length; long st = r.Lo < 0 ? r.Lo + n : r.Lo; long en = r.Hi < 0 ? r.Hi + n : r.Hi; if (!r.Excl) en++; if (st < 0 || st > n) return null; en = Math.Min(en, n); return new RStr(B.ToString((int)st, (int)Math.Max(0, en - st))); }
  public RStr Gsub(object pat, RStr rep) => new RStr(ToString().Replace(Rt.ToS(pat).ToString(), rep.ToString()));
  public RStr Sub(object pat, RStr rep) { var s = ToString(); var p = Rt.ToS(pat).ToString(); int i = s.IndexOf(p, StringComparison.Ordinal); return i < 0 ? Dup() : new RStr(s.Substring(0, i) + rep + s.Substring(i + p.Length)); }
  public RStr Tr(object from, RStr to) { var f = Rt.ToS(from).ToString(); var t = to.ToString(); var sb = new StringBuilder(); foreach (var ch in ToString()) { int i = f.IndexOf(ch); sb.Append(i < 0 ? ch : t[Math.Min(i, t.Length - 1)]); } return new RStr(sb); }
}

public sealed class RSym : IEquatable<RSym> {
  static readonly Dictionary<string, RSym> table = new();
  public readonly string Name;
  RSym(string n) { Name = n; }
  public static RSym Of(string n) { lock (table) { if (!table.TryGetValue(n, out var s)) { s = new RSym(n); table[n] = s; } return s; } }
  public bool Equals(RSym o) => ReferenceEquals(this, o);
  public override string ToString() => Name;
  public RStr ToRStr() => new RStr(Name);
}

public struct RRange {
  public long Lo, Hi; public bool Excl;
  public RRange(long lo, long hi, bool excl) { Lo = lo; Hi = hi; Excl = excl; }
  public IEnumerable<long> Each() { long e = Excl ? Hi : Hi + 1; for (long i = Lo; i < e; i++) yield return i; }
  public List<long> ToA() { var l = new List<long>(); foreach (var i in Each()) l.Add(i); return l; }
  public long Size() => Math.Max(0, (Excl ? Hi : Hi + 1) - Lo);
  public bool Includes(long v) => v >= Lo && (Excl ? v < Hi : v <= Hi);
  public bool Includes(object v) => v is long l && Includes(l);
  public long Sum() { long n = Size(); if (n == 0) return 0; long last = Lo + n - 1; return checked((Lo + last) * n / 2); }
  public override string ToString() => $"{Lo}{(Excl ? "..." : "..")}{Hi}";
}

// A Ruby Hash: insertion-ordered.
public interface IRHash { IEnumerable<(object, object)> Pairs(); object GetObj(object k); object SetObj(object k, object v); long Size(); }
public sealed class RHash<K, V> : IEnumerable<KeyValuePair<K, V>>, IRHash {
  public IEnumerable<(object, object)> Pairs() { foreach (var kv in this) yield return (kv.Key, kv.Value); }
  public object GetObj(object k) => k is K kk ? Get(kk) : Default;
  public object SetObj(object k, object v) => Set((K)k, (V)v);
  public long Size() => count;
  readonly Dictionary<K, int> index = new();
  readonly List<K> keys = new();
  readonly List<V> vals = new();
  readonly List<bool> live = new();
  int count;
  public V Default;
  public RHash() { }
  public RHash(V dflt) { Default = dflt; }
  public long Count => count;
  public V Get(K k) => index.TryGetValue(k, out var i) ? vals[i] : Default;
  public V Set(K k, V v) {
    if (k is RStr s) k = (K)(object)s.Dup();
    if (index.TryGetValue(k, out var i)) vals[i] = v;
    else { index[k] = keys.Count; keys.Add(k); vals.Add(v); live.Add(true); count++; }
    return v;
  }
  public bool ContainsKey(K k) => index.ContainsKey(k);
  public V Delete(K k) {
    if (!index.TryGetValue(k, out var i)) return default;
    index.Remove(k); live[i] = false; count--; var v = vals[i];
    if (keys.Count > 32 && count < keys.Count / 2) Compact();
    return v;
  }
  void Compact() {
    var nk = new List<K>(); var nv = new List<V>();
    for (int i = 0; i < keys.Count; i++) if (live[i]) { nk.Add(keys[i]); nv.Add(vals[i]); }
    keys.Clear(); vals.Clear(); live.Clear(); index.Clear();
    for (int i = 0; i < nk.Count; i++) { index[nk[i]] = i; keys.Add(nk[i]); vals.Add(nv[i]); live.Add(true); }
  }
  public V Fetch(K k) => index.TryGetValue(k, out var i) ? vals[i] : throw new RubyError($"key not found: {Rt.Inspect(k)}", "KeyError");
  public V Fetch(K k, V d) => index.TryGetValue(k, out var i) ? vals[i] : d;
  public List<K> KeyList() { var l = new List<K>(count); for (int i = 0; i < keys.Count; i++) if (live[i]) l.Add(keys[i]); return l; }
  public List<V> ValueList() { var l = new List<V>(count); for (int i = 0; i < keys.Count; i++) if (live[i]) l.Add(vals[i]); return l; }
  public IEnumerator<KeyValuePair<K, V>> GetEnumerator() { for (int i = 0; i < keys.Count; i++) if (live[i]) yield return new KeyValuePair<K, V>(keys[i], vals[i]); }
  IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();
}

// A block or Proc: arguments and the value it answers are boxed.
public delegate object RProcFn(params object[] args);
public sealed class RProc {
  readonly Delegate fn;
  public RProc(Delegate f) { fn = f; }
  public static explicit operator RProc(Func<object> f) => new RProc(f);
  public static explicit operator RProc(Func<object, object> f) => new RProc(f);
  public static explicit operator RProc(Func<object, object, object> f) => new RProc(f);
  public static explicit operator RProc(Func<object, object, object, object> f) => new RProc(f);
  public object Call() => fn is Func<object> f0 ? f0() : fn is Func<object, object> f1 ? f1(null) : Call(new object[0]);
  public object Call(object a) => fn is Func<object, object> f1 ? f1(a) : fn is Func<object> f0 ? f0() : fn is Func<object, object, object> f2 && a is IList l ? f2(At(l, 0), At(l, 1)) : Call(new[] { a });
  public object Call(object a, object b) => fn is Func<object, object, object> f2 ? f2(a, b) : fn is Func<object, object> f1 ? f1(a) : Call(new[] { a, b });
  static object At(IList l, int i) => i < l.Count ? l[i] : null;
  public object Call(object[] a) => fn.DynamicInvoke(Pad(a, fn.Method.GetParameters().Length));
  static object[] Pad(object[] a, int n) { var r = new object[n]; for (int i = 0; i < n && i < a.Length; i++) r[i] = a[i]; return r; }
}

public static class Rt {
  public static readonly Main Main = new Main();
  public static readonly object Stdout = new object(), Stderr = new object();
  public static List<RStr> ARGV = new();
  static readonly OutWriter Out = new OutWriter(Console.OpenStandardOutput());
  // stdout as bytes: UTF-8, except that a byte Integer#chr made (128..255, held
  // as the lone surrogate U+DC80+b, Python's surrogateescape) goes out raw
  public sealed class OutWriter {
    readonly Stream s; readonly byte[] buf = new byte[1 << 16]; int n;
    public OutWriter(Stream st) { s = st; }
    void Byte(byte b) { if (n == buf.Length) Flush(); buf[n++] = b; }
    public void Write(char c) {
      if (c < 0x80) { Byte((byte)c); return; }
      if (c >= 0xDC80 && c <= 0xDCFF) { Byte((byte)(c - 0xDC00)); return; }
      Write(c.ToString());
    }
    public void Write(string str) {
      foreach (var ch in str) {
        if (ch < 0x80) Byte((byte)ch);
        else if (ch >= 0xDC80 && ch <= 0xDCFF) Byte((byte)(ch - 0xDC00));
        else { if (n + 4 > buf.Length) Flush(); n += Encoding.UTF8.GetBytes(new[] { ch }, 0, 1, buf, n); }
      }
    }
    public void Write(StringBuilder sb) { foreach (var chunk in sb.GetChunks()) Write(new string(chunk.Span)); }
    public void Write(CharBuf b) { var a = b.A; for (int i = 0; i < b.Length; i++) { char ch = a[i]; if (ch < 0x80) { if (n == buf.Length) Flush(); buf[n++] = (byte)ch; } else Write(ch); } }
    public void Write(long v) => Write(v.ToString(CultureInfo.InvariantCulture));
    public void Flush() { s.Write(buf, 0, n); n = 0; s.Flush(); }
  }
  public static void Init(string[] args) {
    CultureInfo.DefaultThreadCurrentCulture = CultureInfo.InvariantCulture;
    CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
    foreach (var a in args) ARGV.Add(new RStr(a));
    AppDomain.CurrentDomain.UnhandledException += (s, e) => {
      Out.Flush();
      var ex = e.ExceptionObject as Exception;
      string cls = ex is RubyError re ? re.RubyClass : ex is OverflowException ? "RangeError" : ex is DivideByZeroException ? "ZeroDivisionError" : ex?.GetType().Name;
      Console.Error.WriteLine($"{ex?.Message} ({cls})");
      Environment.Exit(1);
    };
  }
  public static void Flush() => Out.Flush();
  public static object NotImplemented(string what) => throw new RubyError($"{what} is not supported by the C# back end yet", "NotImplementedError");
  static readonly System.Diagnostics.Stopwatch clock = System.Diagnostics.Stopwatch.StartNew();
  public static double Clock() => clock.Elapsed.TotalSeconds;
  public static void Putc(long c) => Out.Write((char)(c & 0xff) < 128 ? (char)(c & 0xff) : (char)(0xDC00 + (c & 0xff)));
  public static void Putc(RStr s) { if (s.B.Length > 0) Out.Write(s.B[0]); }
  public static object ArgvAt(long i) => i < ARGV.Count && i >= -ARGV.Count ? ARGV[(int)(i < 0 ? i + ARGV.Count : i)] : null;

  // ---- output ----
  public static void Puts() => Out.Write('\n');
  public static void Puts(long v) { Out.Write(v); Out.Write('\n'); }
  public static void Puts(double v) { Out.Write(FloatToS(v)); Out.Write('\n'); }
  public static void Puts(bool v) { Out.Write(v ? "true\n" : "false\n"); }
  public static void Puts(RStr s) { if (s is null) { Out.Write('\n'); return; } Out.Write(s.B); if (s.B.Length == 0 || s.B[^1] != '\n') Out.Write('\n'); }
  public static void Puts(object o) {
    if (o is IList l && o is not RStr) { if (l.Count == 0) { Out.Write('\n'); return; } foreach (var e in l) Puts(e); return; }
    Puts(ToS(o));
  }
  public static void Print(object o) => Out.Write(ToS(o).B);
  public static void Print(RStr s) => Out.Write(s.B);
  public static void Print(long v) => Out.Write(v);
  public static void ErrPuts(object o) { Out.Flush(); var s = ToS(o).ToString(); Console.Error.Write(s.EndsWith("\n") ? s : s + "\n"); }
  public static void ErrPrint(object o) { Out.Flush(); Console.Error.Write(ToS(o).ToString()); }
  public static void P(object o) { Out.Write(Inspect(o).B); Out.Write('\n'); }

  // ---- conversion ----
  public static bool Truthy(object o) => o is bool b ? b : o != null;
  public static bool Truthy(bool b) => b;
  public static long ToLong(object o) => o switch {
    long l => l, int i => i, double d => F2I(d), System.Numerics.BigInteger b => checked((long)b), null => throw new RubyError("no implicit conversion from nil to integer", "TypeError"),
    _ => throw new RubyError($"no implicit conversion of {ClassOf(o)} into Integer", "TypeError") };
  public static double ToDouble(object o) => o switch { double d => d, long l => l, int i => i, _ => throw new RubyError($"can't convert {ClassOf(o)} into Float", "TypeError") };
  public static long F2I(double d) {
    if (double.IsNaN(d) || double.IsInfinity(d)) throw new RubyError(FloatToS(d).ToString(), "FloatDomainError");
    return checked((long)Math.Truncate(d));
  }
  public static long Integer(object o) => o switch {
    long l => l, double d => F2I(d), RStr s => ParseInt(s.ToString()),
    null => throw new RubyError("can't convert nil into Integer", "TypeError"), _ => ToLong(o) };
  static long ParseInt(string s) {
    var t = s.Trim().Replace("_", "");
    if (long.TryParse(t, NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out var v)) return v;
    throw new RubyError($"invalid value for Integer(): {new RStr(s).Inspect()}", "ArgumentError");
  }
  public static double Float(object o) => o switch {
    double d => d, long l => l, RStr s => double.Parse(s.ToString(), CultureInfo.InvariantCulture), _ => ToDouble(o) };
  public static string ClassOf(object o) => o switch {
    null => "nil", long => "Integer", double => "Float", RStr => "String", bool b => b ? "true" : "false", RSym => "Symbol",
    RObject r => r.ClassName, IList => "Array", RRange => "Range", _ => o.GetType().Name };

  public static RStr ToS(object o) => o switch {
    null => new RStr(""), RStr s => s, long l => new RStr(l.ToString(CultureInfo.InvariantCulture)), double d => new RStr(FloatToS(d)),
    bool b => new RStr(b ? "true" : "false"), RSym y => new RStr(y.Name), IList => Inspect(o), RRange r => new RStr(r.ToString()),
    System.Numerics.BigInteger bi => new RStr(bi.ToString()), _ => new RStr(o.ToString()) };
  public static RStr ToS(long l) => new RStr(l.ToString(CultureInfo.InvariantCulture));
  public static RStr ToS(long? l) => l is long v ? ToS(v) : new RStr("");
  public static long RoundTo(double d, double digits) => RoundTo(d, (long)digits);
  public static RStr ToS(double d) => new RStr(FloatToS(d));

  public static RStr Inspect(object o) {
    switch (o) {
      case null: return new RStr("nil");
      case RStr s: return s.Inspect();
      case RSym y: return new RStr(":" + y.Name);
      case IList l: {
        var sb = new StringBuilder("[");
        for (int i = 0; i < l.Count; i++) { if (i > 0) sb.Append(", "); sb.Append(Inspect(l[i]).B); }
        return new RStr(sb.Append(']'));
      }
      default:
        if (o is IRHash h) {
          var sb = new StringBuilder("{");
          bool first = true;
          foreach (var (k, v) in h.Pairs()) {
            if (!first) sb.Append(", "); first = false;
            if (k is RSym ks) sb.Append(ks.Name).Append(": "); else sb.Append(Inspect(k).B).Append(" => ");
            sb.Append(Inspect(v).B);
          }
          return new RStr(sb.Append('}'));
        }
        return ToS(o);
    }
  }

  // Ruby's Float#to_s: shortest round-trip digits; fixed notation for
  // 1e-4 <= |x| < 1e16, else d.ddde+XX.
  public static string FloatToS(double d) {
    if (double.IsNaN(d)) return "NaN";
    if (double.IsPositiveInfinity(d)) return "Infinity";
    if (double.IsNegativeInfinity(d)) return "-Infinity";
    if (d == 0) return (1 / d < 0) ? "-0.0" : "0.0";
    string r = d.ToString("R", CultureInfo.InvariantCulture);
    bool neg = r[0] == '-'; if (neg) r = r.Substring(1);
    string mant = r; int exp = 0;
    int ei = r.IndexOfAny(new[] { 'E', 'e' });
    if (ei >= 0) { mant = r.Substring(0, ei); exp = int.Parse(r.Substring(ei + 1), CultureInfo.InvariantCulture); }
    int dot = mant.IndexOf('.');
    string digits = dot >= 0 ? mant.Remove(dot, 1) : mant;
    int pointPos = (dot >= 0 ? dot : mant.Length) + exp;  // decimal point position within digits
    int lead = 0; while (lead < digits.Length - 1 && digits[lead] == '0') { lead++; pointPos--; }
    digits = digits.Substring(lead).TrimEnd('0'); if (digits.Length == 0) digits = "0";
    int e10 = pointPos - 1; // scientific exponent
    string s;
    if (e10 >= 16 || e10 < -4) {
      s = digits.Substring(0, 1) + "." + (digits.Length > 1 ? digits.Substring(1) : "0") + "e" + (e10 < 0 ? "-" : "+") + Math.Abs(e10).ToString("00");
    } else if (pointPos <= 0) {
      s = "0." + new string('0', -pointPos) + digits;
    } else if (pointPos >= digits.Length) {
      s = digits + new string('0', pointPos - digits.Length) + ".0";
    } else s = digits.Substring(0, pointPos) + "." + digits.Substring(pointPos);
    return neg ? "-" + s : s;
  }

  // ---- integer arithmetic with Ruby's rounding ----
  public static long IDiv(long a, long b) {
    if (b == 0) throw new RubyError("divided by 0", "ZeroDivisionError");
    long q = a / b; if ((a % b != 0) && ((a < 0) != (b < 0))) q--; return q;
  }
  public static long IMod(long a, long b) {
    if (b == 0) throw new RubyError("divided by 0", "ZeroDivisionError");
    long m = a % b; if (m != 0 && ((m < 0) != (b < 0))) m += b; return m;
  }
  public static double FMod(double a, double b) { double m = a % b; if (m != 0 && ((m < 0) != (b < 0))) m += b; return m; }
  public static long IPow(long a, long b) {
    if (b < 0) throw new RubyError("negative exponent", "ArgumentError");
    long r = 1; while (b > 0) { if ((b & 1) != 0) r = checked(r * a); b >>= 1; if (b > 0) a = checked(a * a); } return r;
  }
  public static long Shl(long a, long b) => b >= 0 ? (b >= 64 ? (a == 0 ? 0 : throw new OverflowException()) : CheckedShl(a, (int)b)) : Shr(a, -b);
  static long CheckedShl(long a, int b) { long r = a << b; if ((r >> b) != a) throw new OverflowException(); return r; }
  public static long Shr(long a, long b) => b >= 0 ? (b >= 64 ? (a < 0 ? -1 : 0) : a >> (int)b) : Shl(a, -b);
  public static long Cmp(long a, long b) => a < b ? -1 : a > b ? 1 : 0;
  public static long Cmp(double a, double b) => a < b ? -1 : a > b ? 1 : 0;
  public static long Gcd(long a, long b) { a = Math.Abs(a); b = Math.Abs(b); while (b != 0) { var t = a % b; a = b; b = t; } return a; }
  public static long BitLength(long a) { if (a < 0) a = ~a; long n = 0; while (a != 0) { n++; a >>= 1; } return n; }
  public static RStr Chr(long c) => c < 0 || c > 255 ? throw new RubyError($"{c} out of char range", "RangeError") : new RStr(((char)(c < 128 ? c : 0xDC00 + c)).ToString());
  public static long RoundTo(double d, long digits) => F2I(Math.Round(d, (int)digits, MidpointRounding.AwayFromZero));

  // ---- Integer beyond 64 bits ----
  public static System.Numerics.BigInteger ToBig(object o) => o switch {
    System.Numerics.BigInteger b => b, long l => l, int i => i, double d => new System.Numerics.BigInteger(d),
    _ => throw new RubyError($"can't convert {ClassOf(o)} into Integer", "TypeError") };
  public static long BigToLong(System.Numerics.BigInteger b) => (long)b;
  public static object BigNorm(System.Numerics.BigInteger b) => b >= long.MinValue && b <= long.MaxValue ? (object)(long)b : b;
  public static object BigOp(string op, System.Numerics.BigInteger a, double b) => Send((double)a, op, b);
  public static object BigOp(string op, System.Numerics.BigInteger a, System.Numerics.BigInteger b) {
    switch (op) {
      case "+": return BigNorm(a + b); case "-": return BigNorm(a - b); case "*": return BigNorm(a * b);
      case "/": { if (b.IsZero) throw new RubyError("divided by 0", "ZeroDivisionError"); var q = System.Numerics.BigInteger.DivRem(a, b, out var r); if (!r.IsZero && (r.Sign < 0) != (b.Sign < 0)) q -= 1; return BigNorm(q); }
      case "%": { if (b.IsZero) throw new RubyError("divided by 0", "ZeroDivisionError"); var r = System.Numerics.BigInteger.Remainder(a, b); if (!r.IsZero && (r.Sign < 0) != (b.Sign < 0)) r += b; return BigNorm(r); }
      case "**": return BigNorm(System.Numerics.BigInteger.Pow(a, (int)b));
      case "<": return a < b; case ">": return a > b; case "<=": return a <= b; case ">=": return a >= b;
      case "==": return a == b; case "!=": return a != b; case "<=>": return (long)a.CompareTo(b);
      case "&": return BigNorm(a & b); case "|": return BigNorm(a | b); case "^": return BigNorm(a ^ b);
      case "<<": return BigNorm(a << (int)b); case ">>": return BigNorm(a >> (int)b);
    }
    throw new RubyError($"undefined method '{op}' for an instance of Integer", "NoMethodError");
  }

  // a nilable Integer/Float used as a plain one: nil raises, as CRuby's NoMethodError on nil
  public static long V(long x) => x;
  public static long V(long? x) => x ?? throw new RubyError("undefined method for nil (expected Integer)", "NoMethodError");
  public static double V(double x) => x;
  public static double V(double? x) => x ?? throw new RubyError("undefined method for nil (expected Float)", "NoMethodError");
  public static double V(long? x, bool _f) => (double)V(x);

  // ---- equality ----
  public static bool Eq(object a, object b) {
    if (a is long la) { if (b is long lb) return la == lb; if (b is double db) return la == db; return false; }
    if (a is double da) { if (b is double db2) return da == db2; if (b is long lb2) return da == lb2; return false; }
    if (a is null) return b is null;
    if (a is RStr sa) return b is RStr sb && sa.Equals(sb);
    if (a is IList xa && b is IList xb) { if (xa.Count != xb.Count) return false; for (int i = 0; i < xa.Count; i++) if (!Eq(xa[i], xb[i])) return false; return true; }
    return a.Equals(b);
  }
  public static bool Eq(RStr a, RStr b) => a is null ? b is null : a.Equals(b);
  public static bool Eq(long a, long b) => a == b;

  // ---- arrays ----
  // a boxed Array read back as a typed one: the same list when the element types agree, else a converted copy
  public static List<T> AsList<T>(object o) => o is null ? null : o is List<T> same ? same : CastList<T>((IList)o);
  public static List<T> CastList<T>(IList l) { if (l is List<T> same) return same; var r = new List<T>(l.Count); foreach (var e in l) r.Add((T)e); return r; }
  public static List<T> NewArray<T>(long n, T v) { if (n < 0) throw new RubyError("negative array size", "ArgumentError"); var l = new List<T>((int)n); for (long i = 0; i < n; i++) l.Add(v); return l; }
  public static T At<T>(List<T> l, long i) { if (i < 0) i += l.Count; return i >= 0 && i < l.Count ? l[(int)i] : default; }
  public static T ASet<T>(List<T> l, long i, T v) {
    if (i < 0) { i += l.Count; if (i < 0) throw new RubyError("index too small for array", "IndexError"); }
    if (i < l.Count) l[(int)i] = v; else { while (l.Count < i) l.Add(default); l.Add(v); }
    return v;
  }
  public static List<T> Push<T>(List<T> l, T v) { l.Add(v); return l; }
  public static List<T> Unshift<T>(List<T> l, T v) { l.Insert(0, v); return l; }
  public static T Pop<T>(List<T> l) { if (l.Count == 0) return default; var v = l[^1]; l.RemoveAt(l.Count - 1); return v; }
  public static T Shift<T>(List<T> l) { if (l.Count == 0) return default; var v = l[0]; l.RemoveAt(0); return v; }
  public static T First<T>(List<T> l) => l.Count > 0 ? l[0] : default;
  public static T Last<T>(List<T> l) => l.Count > 0 ? l[^1] : default;
  public static List<T> FirstN<T>(List<T> l, long n) => l.GetRange(0, (int)Math.Min(n, l.Count));
  public static long? Index<T>(List<T> l, T v) { for (int i = 0; i < l.Count; i++) if (Eq(l[i], v)) return i; return null; }
  public static T DeleteAt<T>(List<T> l, long i) { if (i < 0) i += l.Count; if (i < 0 || i >= l.Count) return default; var v = l[(int)i]; l.RemoveAt((int)i); return v; }
  public static List<T> Fill<T>(List<T> l, T v) { for (int i = 0; i < l.Count; i++) l[i] = v; return l; }
  public static List<T> Clear<T>(List<T> l) { l.Clear(); return l; }
  public static List<T> Concat<T>(List<T> a, List<T> b) { var r = new List<T>(a.Count + b.Count); r.AddRange(a); r.AddRange(b); return r; }
  public static List<T> ConcatBang<T>(List<T> a, List<T> b) { a.AddRange(b); return a; }
  public static List<T> Repeat<T>(List<T> a, long n) { var r = new List<T>(); for (long i = 0; i < n; i++) r.AddRange(a); return r; }
  public static List<T> ReverseBang<T>(List<T> l) { l.Reverse(); return l; }
  public static List<T> SortBang<T>(List<T> l) { StableSort(l, Comparer<T>.Default.Compare); return l; }
  public static List<T> Reverse<T>(List<T> l) { var r = new List<T>(l); r.Reverse(); return r; }
  public static List<T> Uniq<T>(List<T> l) { var seen = new HashSet<T>(); var r = new List<T>(); foreach (var e in l) if (seen.Add(e)) r.Add(e); return r; }
  public static List<T> Compact<T>(List<T> l) { var r = new List<T>(); foreach (var e in l) if (e != null) r.Add(e); return r; }
  public static List<object> Flatten<T>(List<T> l) { var r = new List<object>(); foreach (var e in l) if (e is IList s) foreach (var x in Flatten(new List<object>((IEnumerable<object>)s))) r.Add(x); else r.Add(e); return r; }
  public static List<T> Slice<T>(List<T> l, long st, long len) { if (st < 0) st += l.Count; if (st < 0 || st > l.Count || len < 0) return null; return l.GetRange((int)st, (int)Math.Min(len, l.Count - st)); }
  public static List<T> Slice<T>(List<T> l, RRange r) { long st = r.Lo < 0 ? r.Lo + l.Count : r.Lo, en = r.Hi < 0 ? r.Hi + l.Count : r.Hi; if (!r.Excl) en++; return Slice(l, st, Math.Max(0, en - st)); }
  public static long Sum(List<long> l) { long s = 0; foreach (var v in l) s = checked(s + v); return s; }
  public static double Sum(List<double> l) {
    // Kahan-Babuska summation, as CRuby's Array#sum
    double s = 0, c = 0; foreach (var v in l) { double t = s + v; if (Math.Abs(s) >= Math.Abs(v)) c += (s - t) + v; else c += (v - t) + s; s = t; } return s + c;
  }
  public static T Min<T>(List<T> l) where T : IComparable<T> { if (l.Count == 0) return default; var m = l[0]; foreach (var v in l) if (v.CompareTo(m) < 0) m = v; return m; }
  public static T Max<T>(List<T> l) where T : IComparable<T> { if (l.Count == 0) return default; var m = l[0]; foreach (var v in l) if (v.CompareTo(m) > 0) m = v; return m; }
  public static List<T> Sort<T>(List<T> l) { var r = new List<T>(l); StableSort(r, Comparer<T>.Default.Compare); return r; }
  public static List<T> SortBy<T, K>(List<T> l, Func<T, K> key) {
    var keys = new List<(K, int)>(l.Count);
    for (int i = 0; i < l.Count; i++) keys.Add((key(l[i]), i));
    var cmp = Comparer<K>.Default;
    keys.Sort((a, b) => cmp.Compare(a.Item1, b.Item1));
    var r = new List<T>(l.Count); foreach (var k in keys) r.Add(l[k.Item2]); return r;
  }
  public static T MinBy<T, K>(List<T> l, Func<T, K> key) { if (l.Count == 0) return default; var cmp = Comparer<K>.Default; T m = l[0]; K mk = key(m); for (int i = 1; i < l.Count; i++) { var k = key(l[i]); if (cmp.Compare(k, mk) < 0) { m = l[i]; mk = k; } } return m; }
  public static T MaxBy<T, K>(List<T> l, Func<T, K> key) { if (l.Count == 0) return default; var cmp = Comparer<K>.Default; T m = l[0]; K mk = key(m); for (int i = 1; i < l.Count; i++) { var k = key(l[i]); if (cmp.Compare(k, mk) > 0) { m = l[i]; mk = k; } } return m; }
  static void StableSort<T>(List<T> l, Comparison<T> c) { var idx = new List<(T, int)>(l.Count); for (int i = 0; i < l.Count; i++) idx.Add((l[i], i)); idx.Sort((a, b) => { int r = c(a.Item1, b.Item1); return r != 0 ? r : a.Item2.CompareTo(b.Item2); }); for (int i = 0; i < l.Count; i++) l[i] = idx[i].Item1; }
  public static RStr Join<T>(List<T> l, RStr sep) { var sb = new StringBuilder(); for (int i = 0; i < l.Count; i++) { if (i > 0) sb.Append(sep.B); sb.Append(l[i] is IList sub ? Join(new List<object>(System.Linq.Enumerable.Cast<object>(sub)), sep).B : ToS(l[i]).B); } return new RStr(sb); }
  public static long Hash<T>(List<T> l) { long h = 7; foreach (var e in l) h = unchecked(h * 31 + (e?.GetHashCode() ?? 0)); return h; }

  // ---- random ----
  static Random rng = new Random(42);
  public static double Rand() => rng.NextDouble();
  public static object Rand(object n) => n is long l ? (object)rng.NextInt64(l) : n is double d ? rng.NextDouble() * d : rng.NextDouble();
  public static long Srand(object seed) { rng = new Random((int)ToLong(seed)); return 0; }

  // ---- format ----
  public static RStr Format(RStr f, object arg) => Format(f, arg is List<object> l ? l.ToArray() : new[] { arg });
  public static RStr Format(RStr fmt, object[] args) {
    var f = fmt.ToString(); var sb = new StringBuilder(); int ai = 0;
    for (int i = 0; i < f.Length; i++) {
      char ch = f[i];
      if (ch != '%') { sb.Append(ch); continue; }
      i++;
      if (i >= f.Length) break;
      if (f[i] == '%') { sb.Append('%'); continue; }
      string flags = ""; while (i < f.Length && "-+ 0#".IndexOf(f[i]) >= 0) flags += f[i++];
      int width = 0; while (i < f.Length && char.IsDigit(f[i])) width = width * 10 + (f[i++] - '0');
      int prec = -1; if (i < f.Length && f[i] == '.') { i++; prec = 0; while (i < f.Length && char.IsDigit(f[i])) prec = prec * 10 + (f[i++] - '0'); }
      char conv = f[i];
      object a = ai < args.Length ? args[ai++] : null;
      string s;
      switch (conv) {
        case 'd': case 'i': { long v = a is double dd ? (long)Math.Floor(dd) : ToLong(a); s = v.ToString(CultureInfo.InvariantCulture); if (flags.Contains('+') && v >= 0) s = "+" + s; break; }
        case 'f': { double v = ToDouble(a); s = v.ToString("F" + (prec < 0 ? 6 : prec), CultureInfo.InvariantCulture); if (flags.Contains('+') && v >= 0) s = "+" + s; break; }
        case 'e': { double v = ToDouble(a); s = v.ToString((prec < 0 ? 6 : prec) == 0 ? "0e+00" : "0." + new string('0', prec < 0 ? 6 : prec) + "e+00", CultureInfo.InvariantCulture); break; }
        case 'g': { double v = ToDouble(a); s = v.ToString("G" + (prec < 0 ? 6 : prec), CultureInfo.InvariantCulture); break; }
        case 'x': s = ToLong(a).ToString("x"); break;
        case 'X': s = ToLong(a).ToString("X"); break;
        case 'o': s = Convert.ToString(ToLong(a), 8); break;
        case 'b': s = Convert.ToString(ToLong(a), 2); break;
        case 's': s = ToS(a).ToString(); if (prec >= 0 && s.Length > prec) s = s.Substring(0, prec); break;
        case 'p': s = Inspect(a).ToString(); break;
        case 'c': s = a is long cl ? ((char)cl).ToString() : ToS(a).ToString(); break;
        default: s = "%" + conv; break;
      }
      if (s.Length < width) {
        if (flags.Contains('-')) s = s.PadRight(width);
        else if (flags.Contains('0') && "dfiexXob".IndexOf(conv) >= 0) { bool sg = s.StartsWith("-") || s.StartsWith("+"); s = sg ? s[0] + s.Substring(1).PadLeft(width - 1, '0') : s.PadLeft(width, '0'); }
        else s = s.PadLeft(width);
      }
      sb.Append(s);
    }
    return new RStr(sb);
  }

  // ---- the dynamic side: operators and calls on values the analysis left untyped ----
  public static object Send(object r, string name, params object[] a) {
    if (r is long x && a.Length == 1 && a[0] is long y) {
      switch (name) {
        case "+": return checked(x + y); case "-": return checked(x - y); case "*": return checked(x * y);
        case "/": return IDiv(x, y); case "%": return IMod(x, y); case "<": return x < y; case ">": return x > y;
        case "<=": return x <= y; case ">=": return x >= y; case "==": return x == y; case "**": return IPow(x, y);
        case "&": return x & y; case "|": return x | y; case "^": return x ^ y; case "<<": return Shl(x, y); case ">>": return Shr(x, y);
      }
    }
    if ((r is double || r is long) && a.Length == 1 && (a[0] is double || a[0] is long)) {
      double p = ToDouble(r), q = ToDouble(a[0]);
      switch (name) {
        case "+": return p + q; case "-": return p - q; case "*": return p * q; case "/": return p / q;
        case "%": return FMod(p, q); case "<": return p < q; case ">": return p > q; case "<=": return p <= q; case ">=": return p >= q;
        case "==": return p == q; case "**": return Math.Pow(p, q);
      }
    }
    if (r is RStr s) {
      if (name == "+" && a.Length == 1) return RStr.Concat(s, (RStr)a[0]);
      if (name == "<<" && a.Length == 1) return s.Append(ToS(a[0]));
      if ((name == "length" || name == "size") && a.Length == 0) return s.Length();
    }
    if (a.Length == 0) {
      switch (name) {
        case "to_i": return r is RStr si ? si.ToI() : (object)ToLong(r);
        case "to_f": return r is RStr sf ? sf.ToF() : (object)ToDouble(r);
        case "to_s": return ToS(r);
        case "inspect": return Inspect(r);
        case "nil?": return r == null;
        case "-@": if (r is long nl) return checked(-nl); if (r is double nd) return -nd; break;
      }
    }
    if (name == "==" && a.Length == 1) return Eq(r, a[0]);
    if (name == "!=" && a.Length == 1) return !Eq(r, a[0]);
    if (name == "to_s" && a.Length == 0) return ToS(r);
    if (name == "nil?" && a.Length == 0) return r == null;
    if (r is IList l) {
      if ((name == "length" || name == "size") && a.Length == 0) return (long)l.Count;
      if (name == "[]" && a.Length == 1 && a[0] is long i) { if (i < 0) i += l.Count; return i >= 0 && i < l.Count ? l[(int)i] : null; }
      if ((name == "<<" || name == "push") && a.Length == 1) { l.Add(a[0]); return l; }
    }
    if (r is IRHash h) {
      if (name == "[]" && a.Length == 1) return h.GetObj(a[0]);
      if (name == "[]=" && a.Length == 2) return h.SetObj(a[0], a[1]);
      if ((name == "size" || name == "length" || name == "count") && a.Length == 0) return h.Size();
    }
    if (r is RObject o) return o.Send(name, a);
    throw new RubyError($"undefined method '{name}' for {(r == null ? "nil" : "an instance of " + ClassOf(r))}", "NoMethodError");
  }
}
}
