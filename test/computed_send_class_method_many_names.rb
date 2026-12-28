# A send of a name only the run knows, on a class, in a program that spells and defines more names than a send
# has arms for beside its receivers' own: the class methods are arms all the same.
LITS = %i[
  lit0 lit1 lit2 lit3 lit4 lit5 lit6 lit7 lit8 lit9 lit10 lit11 lit12 lit13 lit14 lit15 lit16 lit17 lit18
  lit19 lit20 lit21 lit22 lit23 lit24 lit25 lit26 lit27 lit28 lit29 lit30 lit31 lit32 lit33 lit34 lit35 lit36
  lit37 lit38 lit39 lit40 lit41 lit42 lit43 lit44 lit45 lit46 lit47 lit48 lit49 lit50 lit51 lit52 lit53 lit54
  lit55 lit56 lit57 lit58 lit59 lit60 lit61 lit62 lit63 lit64 lit65 lit66 lit67 lit68 lit69 lit70 lit71 lit72
  lit73 lit74 lit75 lit76 lit77 lit78 lit79 lit80 lit81 lit82 lit83 lit84 lit85 lit86 lit87 lit88 lit89 lit90
  lit91 lit92 lit93 lit94 lit95 lit96 lit97 lit98 lit99 lit100 lit101 lit102 lit103 lit104 lit105 lit106
  lit107 lit108 lit109 lit110 lit111 lit112 lit113 lit114 lit115 lit116 lit117 lit118 lit119 lit120 lit121
  lit122 lit123 lit124 lit125 lit126 lit127 lit128 lit129 lit130 lit131 lit132 lit133 lit134 lit135 lit136
  lit137 lit138 lit139 lit140 lit141 lit142 lit143 lit144 lit145 lit146 lit147 lit148 lit149 lit150 lit151
  lit152 lit153 lit154 lit155 lit156 lit157 lit158 lit159 lit160 lit161 lit162 lit163 lit164 lit165 lit166
  lit167 lit168 lit169 lit170 lit171 lit172 lit173 lit174 lit175 lit176 lit177 lit178 lit179 lit180 lit181
  lit182 lit183 lit184 lit185 lit186 lit187 lit188 lit189 lit190 lit191 lit192 lit193 lit194 lit195 lit196
  lit197 lit198 lit199 lit200 lit201 lit202 lit203 lit204 lit205 lit206 lit207 lit208 lit209 lit210 lit211
  lit212 lit213 lit214 lit215 lit216 lit217 lit218 lit219 lit220 lit221 lit222 lit223 lit224 lit225 lit226
  lit227 lit228 lit229 lit230 lit231 lit232 lit233 lit234 lit235 lit236 lit237 lit238 lit239 lit240 lit241
  lit242 lit243 lit244 lit245 lit246 lit247 lit248 lit249 lit250 lit251 lit252 lit253 lit254 lit255 lit256
  lit257 lit258 lit259 lit260 lit261 lit262 lit263 lit264 lit265 lit266 lit267 lit268 lit269 lit270 lit271
  lit272 lit273 lit274 lit275 lit276 lit277 lit278 lit279 lit280 lit281 lit282 lit283 lit284 lit285 lit286
  lit287 lit288 lit289 lit290 lit291 lit292 lit293 lit294 lit295 lit296 lit297 lit298 lit299
]
class Odd
  attr_reader :v
  def initialize(v) = @v = v
  def self.make(v) = new(v)
  def self.none = 0
end
class Many
  def q0(a) = [0, a]; def q1(a) = [1, a]; def q2(a) = [2, a]; def q3(a) = [3, a]; def q4(a) = [4, a];
  def q5(a) = [5, a]; def q6(a) = [6, a]; def q7(a) = [7, a]; def q8(a) = [8, a]; def q9(a) = [9, a];
  def q10(a) = [10, a]; def q11(a) = [11, a]; def q12(a) = [12, a]; def q13(a) = [13, a];
  def q14(a) = [14, a]; def q15(a) = [15, a]; def q16(a) = [16, a]; def q17(a) = [17, a];
  def q18(a) = [18, a]; def q19(a) = [19, a]; def q20(a) = [20, a]; def q21(a) = [21, a];
  def q22(a) = [22, a]; def q23(a) = [23, a]; def q24(a) = [24, a]; def q25(a) = [25, a];
  def q26(a) = [26, a]; def q27(a) = [27, a]; def q28(a) = [28, a]; def q29(a) = [29, a];
  def q30(a) = [30, a]; def q31(a) = [31, a]; def q32(a) = [32, a]; def q33(a) = [33, a];
  def q34(a) = [34, a]; def q35(a) = [35, a]; def q36(a) = [36, a]; def q37(a) = [37, a];
  def q38(a) = [38, a]; def q39(a) = [39, a]; def q40(a) = [40, a]; def q41(a) = [41, a];
  def q42(a) = [42, a]; def q43(a) = [43, a]; def q44(a) = [44, a]; def q45(a) = [45, a];
  def q46(a) = [46, a]; def q47(a) = [47, a]; def q48(a) = [48, a]; def q49(a) = [49, a];
  def q50(a) = [50, a]; def q51(a) = [51, a]; def q52(a) = [52, a]; def q53(a) = [53, a];
  def q54(a) = [54, a]; def q55(a) = [55, a]; def q56(a) = [56, a]; def q57(a) = [57, a];
  def q58(a) = [58, a]; def q59(a) = [59, a]; def q60(a) = [60, a]; def q61(a) = [61, a];
  def q62(a) = [62, a]; def q63(a) = [63, a]; def q64(a) = [64, a]; def q65(a) = [65, a];
  def q66(a) = [66, a]; def q67(a) = [67, a]; def q68(a) = [68, a]; def q69(a) = [69, a];
  def q70(a) = [70, a]; def q71(a) = [71, a]; def q72(a) = [72, a]; def q73(a) = [73, a];
  def q74(a) = [74, a]; def q75(a) = [75, a]; def q76(a) = [76, a]; def q77(a) = [77, a];
  def q78(a) = [78, a]; def q79(a) = [79, a]; def q80(a) = [80, a]; def q81(a) = [81, a];
  def q82(a) = [82, a]; def q83(a) = [83, a]; def q84(a) = [84, a]; def q85(a) = [85, a];
  def q86(a) = [86, a]; def q87(a) = [87, a]; def q88(a) = [88, a]; def q89(a) = [89, a];
  def q90(a) = [90, a]; def q91(a) = [91, a]; def q92(a) = [92, a]; def q93(a) = [93, a];
  def q94(a) = [94, a]; def q95(a) = [95, a]; def q96(a) = [96, a]; def q97(a) = [97, a];
  def q98(a) = [98, a]; def q99(a) = [99, a]; def q100(a) = [100, a]; def q101(a) = [101, a];
  def q102(a) = [102, a]; def q103(a) = [103, a]; def q104(a) = [104, a]; def q105(a) = [105, a];
  def q106(a) = [106, a]; def q107(a) = [107, a]; def q108(a) = [108, a]; def q109(a) = [109, a];
  def q110(a) = [110, a]; def q111(a) = [111, a]; def q112(a) = [112, a]; def q113(a) = [113, a];
  def q114(a) = [114, a]; def q115(a) = [115, a]; def q116(a) = [116, a]; def q117(a) = [117, a];
  def q118(a) = [118, a]; def q119(a) = [119, a]; def q120(a) = [120, a]; def q121(a) = [121, a];
  def q122(a) = [122, a]; def q123(a) = [123, a]; def q124(a) = [124, a]; def q125(a) = [125, a];
  def q126(a) = [126, a]; def q127(a) = [127, a]; def q128(a) = [128, a]; def q129(a) = [129, a];
  def q130(a) = [130, a]; def q131(a) = [131, a]; def q132(a) = [132, a]; def q133(a) = [133, a];
  def q134(a) = [134, a]; def q135(a) = [135, a]; def q136(a) = [136, a]; def q137(a) = [137, a];
  def q138(a) = [138, a]; def q139(a) = [139, a]; def q140(a) = [140, a]; def q141(a) = [141, a];
  def q142(a) = [142, a]; def q143(a) = [143, a]; def q144(a) = [144, a]; def q145(a) = [145, a];
  def q146(a) = [146, a]; def q147(a) = [147, a]; def q148(a) = [148, a]; def q149(a) = [149, a];
  def q150(a) = [150, a]; def q151(a) = [151, a]; def q152(a) = [152, a]; def q153(a) = [153, a];
  def q154(a) = [154, a]; def q155(a) = [155, a]; def q156(a) = [156, a]; def q157(a) = [157, a];
  def q158(a) = [158, a]; def q159(a) = [159, a]; def q160(a) = [160, a]; def q161(a) = [161, a];
  def q162(a) = [162, a]; def q163(a) = [163, a]; def q164(a) = [164, a]; def q165(a) = [165, a];
  def q166(a) = [166, a]; def q167(a) = [167, a]; def q168(a) = [168, a]; def q169(a) = [169, a];
  def q170(a) = [170, a]; def q171(a) = [171, a]; def q172(a) = [172, a]; def q173(a) = [173, a];
  def q174(a) = [174, a]; def q175(a) = [175, a]; def q176(a) = [176, a]; def q177(a) = [177, a];
  def q178(a) = [178, a]; def q179(a) = [179, a]; def q180(a) = [180, a]; def q181(a) = [181, a];
  def q182(a) = [182, a]; def q183(a) = [183, a]; def q184(a) = [184, a]; def q185(a) = [185, a];
  def q186(a) = [186, a]; def q187(a) = [187, a]; def q188(a) = [188, a]; def q189(a) = [189, a];
  def q190(a) = [190, a]; def q191(a) = [191, a]; def q192(a) = [192, a]; def q193(a) = [193, a];
  def q194(a) = [194, a]; def q195(a) = [195, a]; def q196(a) = [196, a]; def q197(a) = [197, a];
  def q198(a) = [198, a]; def q199(a) = [199, a]; def q200(a) = [200, a]; def q201(a) = [201, a];
  def q202(a) = [202, a]; def q203(a) = [203, a]; def q204(a) = [204, a]; def q205(a) = [205, a];
  def q206(a) = [206, a]; def q207(a) = [207, a]; def q208(a) = [208, a]; def q209(a) = [209, a];
  def q210(a) = [210, a]; def q211(a) = [211, a]; def q212(a) = [212, a]; def q213(a) = [213, a];
  def q214(a) = [214, a]; def q215(a) = [215, a]; def q216(a) = [216, a]; def q217(a) = [217, a];
  def q218(a) = [218, a]; def q219(a) = [219, a]; def q220(a) = [220, a]; def q221(a) = [221, a];
  def q222(a) = [222, a]; def q223(a) = [223, a]; def q224(a) = [224, a]; def q225(a) = [225, a];
  def q226(a) = [226, a]; def q227(a) = [227, a]; def q228(a) = [228, a]; def q229(a) = [229, a];
  def q230(a) = [230, a]; def q231(a) = [231, a]; def q232(a) = [232, a]; def q233(a) = [233, a];
  def q234(a) = [234, a]; def q235(a) = [235, a]; def q236(a) = [236, a]; def q237(a) = [237, a];
  def q238(a) = [238, a]; def q239(a) = [239, a]; def q240(a) = [240, a]; def q241(a) = [241, a];
  def q242(a) = [242, a]; def q243(a) = [243, a]; def q244(a) = [244, a]; def q245(a) = [245, a];
  def q246(a) = [246, a]; def q247(a) = [247, a]; def q248(a) = [248, a]; def q249(a) = [249, a];
  def q250(a) = [250, a]; def q251(a) = [251, a]; def q252(a) = [252, a]; def q253(a) = [253, a];
  def q254(a) = [254, a]; def q255(a) = [255, a]; def q256(a) = [256, a]; def q257(a) = [257, a];
  def q258(a) = [258, a]; def q259(a) = [259, a]; def q260(a) = [260, a]; def q261(a) = [261, a];
  def q262(a) = [262, a]; def q263(a) = [263, a]; def q264(a) = [264, a]; def q265(a) = [265, a];
  def q266(a) = [266, a]; def q267(a) = [267, a]; def q268(a) = [268, a]; def q269(a) = [269, a];
  def q270(a) = [270, a]; def q271(a) = [271, a]; def q272(a) = [272, a]; def q273(a) = [273, a];
  def q274(a) = [274, a]; def q275(a) = [275, a]; def q276(a) = [276, a]; def q277(a) = [277, a];
  def q278(a) = [278, a]; def q279(a) = [279, a]; def q280(a) = [280, a]; def q281(a) = [281, a];
  def q282(a) = [282, a]; def q283(a) = [283, a]; def q284(a) = [284, a]; def q285(a) = [285, a];
  def q286(a) = [286, a]; def q287(a) = [287, a]; def q288(a) = [288, a]; def q289(a) = [289, a];
  def q290(a) = [290, a]; def q291(a) = [291, a]; def q292(a) = [292, a]; def q293(a) = [293, a];
  def q294(a) = [294, a]; def q295(a) = [295, a]; def q296(a) = [296, a]; def q297(a) = [297, a];
  def q298(a) = [298, a]; def q299(a) = [299, a];
end
def sd(o, n, a) = o.__send__(n, a)
def sd2(o, n, a) = o.__send__("#{n}", a)
p LITS.size, Many.new.q1(1)
[[Odd, "make"], [5, :+], [Many.new, "q299"]].each { |o, n| p sd(o, n.to_sym, 3).class }
[[Odd, "make"], [5, :+], [Many.new, "q299"]].each { |o, n| p sd2(o, n, 3).class }
p Odd.none
begin
  sd(Odd, :lit3, 1)
rescue NoMethodError => e
  puts e.message
end
