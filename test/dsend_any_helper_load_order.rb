# Methods defined, replaced, removed and made private while the program
# loads, reached by sends of a run-time name: more than 256 names share one
# dispatch, whose cases follow the statements that send
class Base
  def meth(*a) = [:meth1, a]
  def gone(*a) = [:gone, a]
  def und(*a) = [:und, a]
  def vis(*a) = [:vis, a]
  def sup(*a) = [:sup, a]
end
class Kid < Base
  def sup(*a) = [:kid_sup, super]
  def gone(*a) = [:kid_gone, a]
  def rem(*a) = [:rem, a]
  undef_method :und
end
class Asks < Base
  def respond_to_missing?(n, all = false) = n == :ghost || super
end
class Kid
  remove_method :rem
end
class Many
  def n0 = 0; def n1 = 1; def n2 = 2; def n3 = 3; def n4 = 4; def n5 = 5; def n6 = 6; def n7 = 7; def n8 = 8; def n9 = 9
  def n10 = 10; def n11 = 11; def n12 = 12; def n13 = 13; def n14 = 14; def n15 = 15; def n16 = 16; def n17 = 17; def n18 = 18; def n19 = 19
  def n20 = 20; def n21 = 21; def n22 = 22; def n23 = 23; def n24 = 24; def n25 = 25; def n26 = 26; def n27 = 27; def n28 = 28; def n29 = 29
  def n30 = 30; def n31 = 31; def n32 = 32; def n33 = 33; def n34 = 34; def n35 = 35; def n36 = 36; def n37 = 37; def n38 = 38; def n39 = 39
  def n40 = 40; def n41 = 41; def n42 = 42; def n43 = 43; def n44 = 44; def n45 = 45; def n46 = 46; def n47 = 47; def n48 = 48; def n49 = 49
  def n50 = 50; def n51 = 51; def n52 = 52; def n53 = 53; def n54 = 54; def n55 = 55; def n56 = 56; def n57 = 57; def n58 = 58; def n59 = 59
  def n60 = 60; def n61 = 61; def n62 = 62; def n63 = 63; def n64 = 64; def n65 = 65; def n66 = 66; def n67 = 67; def n68 = 68; def n69 = 69
  def n70 = 70; def n71 = 71; def n72 = 72; def n73 = 73; def n74 = 74; def n75 = 75; def n76 = 76; def n77 = 77; def n78 = 78; def n79 = 79
  def n80 = 80; def n81 = 81; def n82 = 82; def n83 = 83; def n84 = 84; def n85 = 85; def n86 = 86; def n87 = 87; def n88 = 88; def n89 = 89
  def n90 = 90; def n91 = 91; def n92 = 92; def n93 = 93; def n94 = 94; def n95 = 95; def n96 = 96; def n97 = 97; def n98 = 98; def n99 = 99
  def n100 = 100; def n101 = 101; def n102 = 102; def n103 = 103; def n104 = 104; def n105 = 105; def n106 = 106; def n107 = 107; def n108 = 108; def n109 = 109
  def n110 = 110; def n111 = 111; def n112 = 112; def n113 = 113; def n114 = 114; def n115 = 115; def n116 = 116; def n117 = 117; def n118 = 118; def n119 = 119
  def n120 = 120; def n121 = 121; def n122 = 122; def n123 = 123; def n124 = 124; def n125 = 125; def n126 = 126; def n127 = 127; def n128 = 128; def n129 = 129
  def n130 = 130; def n131 = 131; def n132 = 132; def n133 = 133; def n134 = 134; def n135 = 135; def n136 = 136; def n137 = 137; def n138 = 138; def n139 = 139
  def n140 = 140; def n141 = 141; def n142 = 142; def n143 = 143; def n144 = 144; def n145 = 145; def n146 = 146; def n147 = 147; def n148 = 148; def n149 = 149
  def n150 = 150; def n151 = 151; def n152 = 152; def n153 = 153; def n154 = 154; def n155 = 155; def n156 = 156; def n157 = 157; def n158 = 158; def n159 = 159
  def n160 = 160; def n161 = 161; def n162 = 162; def n163 = 163; def n164 = 164; def n165 = 165; def n166 = 166; def n167 = 167; def n168 = 168; def n169 = 169
  def n170 = 170; def n171 = 171; def n172 = 172; def n173 = 173; def n174 = 174; def n175 = 175; def n176 = 176; def n177 = 177; def n178 = 178; def n179 = 179
  def n180 = 180; def n181 = 181; def n182 = 182; def n183 = 183; def n184 = 184; def n185 = 185; def n186 = 186; def n187 = 187; def n188 = 188; def n189 = 189
  def n190 = 190; def n191 = 191; def n192 = 192; def n193 = 193; def n194 = 194; def n195 = 195; def n196 = 196; def n197 = 197; def n198 = 198; def n199 = 199
  def n200 = 200; def n201 = 201; def n202 = 202; def n203 = 203; def n204 = 204; def n205 = 205; def n206 = 206; def n207 = 207; def n208 = 208; def n209 = 209
  def n210 = 210; def n211 = 211; def n212 = 212; def n213 = 213; def n214 = 214; def n215 = 215; def n216 = 216; def n217 = 217; def n218 = 218; def n219 = 219
  def n220 = 220; def n221 = 221; def n222 = 222; def n223 = 223; def n224 = 224; def n225 = 225; def n226 = 226; def n227 = 227; def n228 = 228; def n229 = 229
  def n230 = 230; def n231 = 231; def n232 = 232; def n233 = 233; def n234 = 234; def n235 = 235; def n236 = 236; def n237 = 237; def n238 = 238; def n239 = 239
  def n240 = 240; def n241 = 241; def n242 = 242; def n243 = 243; def n244 = 244; def n245 = 245; def n246 = 246; def n247 = 247; def n248 = 248; def n249 = 249
  def n250 = 250; def n251 = 251; def n252 = 252; def n253 = 253; def n254 = 254; def n255 = 255; def n256 = 256; def n257 = 257; def n258 = 258; def n259 = 259
end
SOME = %i[meth gone und vis sup rem late ali mix]
NAMES = SOME + %i[respond_to? zzz]
NAMES.concat %i[n0 n1 n2 n3 n4 n5 n6 n7 n8 n9 n10 n11 n12 n13 n14 n15 n16 n17 n18 n19]
NAMES.concat %i[n20 n21 n22 n23 n24 n25 n26 n27 n28 n29 n30 n31 n32 n33 n34 n35 n36 n37 n38 n39]
NAMES.concat %i[n40 n41 n42 n43 n44 n45 n46 n47 n48 n49 n50 n51 n52 n53 n54 n55 n56 n57 n58 n59]
NAMES.concat %i[n60 n61 n62 n63 n64 n65 n66 n67 n68 n69 n70 n71 n72 n73 n74 n75 n76 n77 n78 n79]
NAMES.concat %i[n80 n81 n82 n83 n84 n85 n86 n87 n88 n89 n90 n91 n92 n93 n94 n95 n96 n97 n98 n99]
NAMES.concat %i[n100 n101 n102 n103 n104 n105 n106 n107 n108 n109 n110 n111 n112 n113 n114 n115 n116 n117 n118 n119]
NAMES.concat %i[n120 n121 n122 n123 n124 n125 n126 n127 n128 n129 n130 n131 n132 n133 n134 n135 n136 n137 n138 n139]
NAMES.concat %i[n140 n141 n142 n143 n144 n145 n146 n147 n148 n149 n150 n151 n152 n153 n154 n155 n156 n157 n158 n159]
NAMES.concat %i[n160 n161 n162 n163 n164 n165 n166 n167 n168 n169 n170 n171 n172 n173 n174 n175 n176 n177 n178 n179]
NAMES.concat %i[n180 n181 n182 n183 n184 n185 n186 n187 n188 n189 n190 n191 n192 n193 n194 n195 n196 n197 n198 n199]
NAMES.concat %i[n200 n201 n202 n203 n204 n205 n206 n207 n208 n209 n210 n211 n212 n213 n214 n215 n216 n217 n218 n219]
NAMES.concat %i[n220 n221 n222 n223 n224 n225 n226 n227 n228 n229 n230 n231 n232 n233 n234 n235 n236 n237 n238 n239]
NAMES.concat %i[n240 n241 n242 n243 n244 n245 n246 n247 n248 n249 n250 n251 n252 n253 n254 n255 n256 n257 n258 n259]

def splat(r, m, *a) = r.__send__(m, *a)
def pub(r, m, *a) = r.public_send(m, *a)
def blk(r, m, *a, &b) = r.send(m, *a, &b)
def computed(r, m, *a) = r.__send__(:"#{m}", *a)
def try
  yield
rescue NoMethodError => e
  e.message
end
def all(tag)
  [Base.new, Kid.new, Asks.new, Many.new, "s", nil].each do |o|
    SOME.each do |m|
      p [tag, o.class, m, try { splat(o, m) }, try { pub(o, m, 1, "x") }, try { blk(o, m, 1) { 2 } }, try { computed(o, m) }]
    end
    p [tag, splat(o, :respond_to?, :late), splat(o, :respond_to?, :ghost), computed(o, :respond_to?, :ghost), try { splat(o, :zzz, 1) }]
  end
end

p NAMES.size, splat(Base.new, :meth, 1, "x"), try { pub(7, :n1) }
all(1)
class Base
  def meth(*a) = [:meth2, a]
  remove_method :gone
  private :vis
  def late(*a) = [:late, a]
  alias_method :ali, :meth
end
class Kid
  remove_method :sup
  undef_method :late
end
all(2)
module Mix
  def mix(*a) = [:mix, a, helped]
  def helped = :helped1
end
class Base
  include Mix
  remove_method :sup
  public :vis
  def method_missing(m, *a) = m == :zzz ? [:zzz, a] : super
  def respond_to_missing?(m, all = false) = m == :zzz || super
end
module Mix
  def helped = :helped2
end
all(3)
o = Base.new
def o.meth(*a) = [:single, a, super]
p splat(o, :meth, 1), pub(o, :meth, "x"), blk(o, :meth), computed(o, :meth)
