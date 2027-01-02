/*
 * engine/world/bmap_remade.c -- the table of remade models (bmap_remade.h):
 * one line a model, its builder and the builder's settings for it.
 */

#include <string.h>

#include "bmap_remade.h"

/* the warp pads' rings: the height of each grey of the picture, the rim lowest and the bright ring highest */
#define PAD_RISE "rise=BDC5CD:0.6+949494:1.2+9C9C9C:1.5+ACACAC:1.8+BDBDBD:2.1+CDCDD5:2.4+CDCDCD:2.4"

/* the rocks: `key` is the shadow painted round the foot (in water: the ripple's colours, from the rock outward) */
#define ROCK_CAVE  "key=313131,faces=cave"
#define ROCK_OPEN  "key=6A6A7B,faces=open"
#define ROCK_WATER "key=ACE6FF+6AA4C5+52839C+41627B,ripple=1,faces=water"

static const BmapRemade k_remade[] = {
    { "b0_00040", rm_rock, ROCK_CAVE },             /* small cave rock */
    { "b0_00039", rm_rock, ROCK_CAVE },             /* cave rock */
    { "b1_00258", rm_rock, ROCK_OPEN },             /* small open-air rock */
    { "b1_00021", rm_rock, ROCK_OPEN },             /* open-air rock */
    { "b1_00055", rm_rock, ROCK_WATER },            /* small rock in water */
    { "b1_00054", rm_rock, ROCK_WATER },            /* rock in water */
    /* vase on a pedestal (Relic Castle): four bosses round it */
    { "b0_00043", rm_rock,
      "lean=1,mouth=8,sink=0,high=1.7,bump=1.5,fat=1,rimw=1,lip=2,wrap=lathe,around=4,reach=6,"
      "boss=C5AC94+DEBDA4+E6CDB4+F6DECD,rest=1" },
    { "b0_00094", rm_cushion, "" },                 /* pouffe, orange (living rooms) */
    { "b0_00095", rm_cushion, "" },                 /* pouffe, blue (living rooms) */
    /* bottles, one standing and one lying behind it (Dreamyard) */
    { "b0_00029", rm_bottles,
      "stand=4:0:1+1+1+1+2+3+3+3+3+3+3+3+3+3,lie=8:8:15:3,own=523939+9C7B52+6A5252,line=414141+393939+313131+395A5A" },
    { "b1_00192", rm_disc, PAD_RISE },              /* warp pad (Pokemon League) */
    { "b0_00108", rm_disc, PAD_RISE },              /* warp pad (Opelucid Gym) */
    /* warp pad, green (Opelucid Gym): its glowing rings seen from both sides */
    { "b0_00106", rm_tower, "two=-20:20:3.2:40" },
    /* warp pad, blue (Nimbasa City, Pokemon League): its glowing rings seen from both sides */
    { "b0_00107", rm_tower, "two=-20:20:3.2:40" },
    /* broken bench (Dreamyard): the bent plank and its legs seen from both sides */
    { "b0_00066", rm_tower, "two=-30:30:0:20" },
    /* draped tent (Pokemon League): its fabric seen from outside too (the back is the lining seen through the
     * door) */
    { "b0_00122", rm_tower,
      "hide=-240:-30:280:450:-220:-160:0,shell=-240:-30:280:400:-215:-165:0.15:-0.309,two=-240:-30:280:450" },
    /* Cold Storage walkway: each crate and ice block closed about its own middle */
    { "b0_00137", rm_tower, "props=0:2000:3" },
    /* house, curved orange roof (Striaton): back wall in its sides' plaster, the roof's curve and the west wing
     * turned round, chimney closed */
    { "b1_00006", rm_tower,
      "corner=2,wall=43:-43:43:-39.3:3.5:39,"
      "decal=14.9:26:20:18.2:34.6:10.2:33.2:0:21.7:-39.42+17.1:26:20:17:35.2:9:33.7:0:21.35:-39.55,"
      "mirror=-46:46:38:62:-11.15:12:23:60+-69.5:-42.5:3:86:-11.55:7:10:11+-68:-61:38:92:-24.3:-22:-20,"
      "two=42.9:53.2:3:56" },

    /* ruined house, blue roof (Dreamyard): no back by design; its walls and broken roof seen from inside too */
    { "b1_00032", rm_tower,
      "snap=-25.3:42.7:7.1:2+25:42.7:7.1:2+25:40.7:7.1:2+-25.3:40.7:7.1:2,clipz=-30+2.2:-24.1:-23.9+2.2:23.9:24.1,"
      "cutx=-24:24:2.1:4.5,panelz=8:40:20:24:64:2.2:5:42+8:-40:20:-64:-24:2.2:5:42,"
      "mirror=-64.1:64.1:41.9:68.1:5.1:7.9:8.1,two=-70:70:3:80" },
    /* cottage, orange roof (Striaton): a back wall in its sides' plaster up under the eave, the chimneys closed */
    { "b1_00044", rm_tower,
      "corner=1,wall=36:-36:36:-24:4:34,"
      "decal=18:24:24:18.5:30.7:20.5:32.8:0:24.75:-24.12+20:24:24:17.4:31.8:19.6:33.2:0:24.5:-24.25,"
      "panel=36:-20:36:-36:36:-24:34:46,"
      "mirror=23.5:30.6:48:58:-16.1:-20:-12+-30.6:-23.5:48:58:-16.1:-20:-12+23.5:30.6:48:58:12.35:9:16+"
      "-30.6:-23.5:48:58:12.35:9:16" },
    /* lighthouse: its back from the front, the lantern and beams seen from both sides */
    { "b1_00047", rm_tower, "twofirst=1,mirror=-26:26:3:100:0,two=-18.1:18.1:61.5:85+-12.1:12.1:67:68" },
    /* stone house: a back wall in the front's stone, lower wall and gable band */
    { "b1_00062", rm_tower, "panelz=24:-27:20:-30:32:-28:4:34+24:20:40:-30:32:-28:34:51" },
    /* stone house: a back wall in the front's stone, lower wall and gable band */
    { "b1_00063", rm_tower, "panelz=16:20:20:-32:32:-32:4:34+16:20:40:-32:32:-32:34:52" },
    /* stone house and its reflection in the water: a back wall in the front's stone for each */
    { "b1_00064", rm_tower,
      "panelz=16:0:17:-36:36:-32:6:28+16:0:34:-36:36:-32:28:40+16:0:-16:-36:36:-32:-24:-8+"
      "16:0:-29:-36:36:-32:-36:-24" },
    /* gym hall: a plain back in the sides' bands, the back corner columns closed, the roof lamps from both
     * sides */
    { "b1_00108", rm_tower,
      "two=-88:-72:122:143+88:104:122:143,wall=88:-72:88:-72:5:61+88:-72:88:-72:61:113+88:-72:88:-72:113.2:125,"
      "mirror=-82:-72:2:116:-54:-45:-39+88:98:2:116:-54:-45:-39" },
    /* theme park centrepiece: the round base and the two domes turned half round, the base without its gate,
     * the figures from both sides */
    { "b1_00111", rm_tower,
      "two=-140:140:62:215,"
      "halfturn=0:8.8:95:-5:185:0:60:-200:-26.6+0:8.8:95:-5:185:0:60:26.6:200+4:0:0:-5:185:95:190:-60:70:6+"
      "-79:29:0:-5:185:60:140:-125:-35:4,"
      "panelz=117:24:20:-26.7:26.7:-99.4:7:44" },
    /* neon dome: the back is the front without the porch, its right half mirrored and its left half turned
     * round, meeting in the middle; the ledge ends cut at the new back corners; sign and roof emblem seen from
     * both sides */
    { "b1_00130", rm_tower,
      "two=-66:-46:0:22+-16.5:16.5:64:82,"
      "mirror=-75:75:47.9:62:-9+-8.3:75:0:60.5:-16:46:57:0:0:999+-3.9:75:0:60.5:-16:-100:46:0:0:999,"
      "halfturn=0:-16:60:-5:185:0:60.5:-8.3:75:-1:0.1:-999:0,clipz=-60.3:58.5:68+-60.3:-68:-58.5" },
    /* bin: its back the front turned half round (the bin is the same both ways round), seen from both sides
     * inside */
    { "b1_00156", rm_tower, "halfturn=0:-2:0:30:150:0:14.2,two=-8:8:0:15" },
    /* shrine house: a back wall in the sides' plaster, the roof's eave and ridge mirrored back */
    { "b1_00178", rm_tower, "wall=36:-31:36:-30:4:47,mirror=-41:45:35:65:-4" },
    /* tall tower: the shaft and the base turned half round without the sign, the porch's far side mirrored */
    { "b1_00204", rm_tower,
      "two=-53:-28:0:57,mirror=-63:-24:0:66:-0.5,"
      "halfturn=51:0:0:-180:180:62:400:-21:120:-1:1+37:0:0:-180:180:0:64:-25:120" },
    { "b1_00291", rm_tower, "two=-14:19:0:40" },    /* parasol and chair: seen from both sides */
    /* Liberty Garden, the island: the gangway to the ferry has its plank edge, beam and posts' sides on its
     * south side only, the north side made the same (the posts about their own middle); the dirt bank along the
     * island's edge carried on down the cliff under it to the ledge at the water, as seen from inland; the
     * flower terraces' dirt edge (lip and drop one strip) given its inland side down to the water */
    { "m00101", rm_mesh,
      "tower@-257:-127:-9.5:14.1:-69:-43|seal=0,"
      "mirror=-257:-127:1.9:14.1:-56:-47:-43+-240:-168:-9.2:9.2:-51:-48.1:-47.9,under=10:-257:-127:-69:-43;"
      "tower|seal=0,bankdown=-144:11.33:10.67:-144:6:5.33,backof=-259:-3.33:90.67" },
    /* ferry (Liberty Garden): glass right behind each window hole, so the set-back glass leaves no gap to see
     * the empty hull through */
    { "b1_00209", rm_tower, "seal=0,pane=0:0.3" },
    /* Nuvema Town, the player's bedroom (the starter battle): south wall in the room's bands, the bed's north
     * side, the desk's north end, the furniture lowered onto the floor, the pouffe and the console and remotes
     * as bodies */
    { "m00505", rm_mesh,
      "tower@-116:-82:-1.6:12:-146:-113|seal=2,mirror=-115:-83.5:-1.1:5.1:-130:-118.5:-115:0,"
      "panelx=-84:-130:5:-83.6:-145:-115:-1:11:1;"
      "tower@-239:-225:0.3:13:-159:-113|seal=2,band=-232:6:-114:-238:-226:-158:0.5:12.5:0.5:12.5;"
      "tower@-239:-225:-0.1:16:-176:-160|seal=2;"
      "tower|seal=0,"
      "band=-110:5:-234:-240:-80:-112:-2:13.9:-2:13.9+-200:20:-234:-240:-136:-112:13.9:34.2:13.9:58.2+"
      "-110:30:-234:-136.3:-80:-112:13.9:58.2:13.9:58.2+-188:47.6:-234:-240:-136:-112:34.2:37:58.2:61+"
      "-110:59.5:-234:-136.3:-80:-112:58.2:61:58.2:61+-188:50.4:-234:-240:-136:-112:37:39.9:61:63.9+"
      "-110:62.5:-234:-136.3:-80:-112:61:63.9:61:63.9+-188:56:-234:-240:-136:-112:39.9:48:63.9:72+"
      "-110:68:-234:-136.3:-80:-112:63.9:72:63.9:72;"
      "cushion@-222:-208:0:3:-143:-129|top=1,px=16,half=6.2,rad=1.2,high=4,floor=3.93;"
      "box@-210:-200:1:14:-205:-194|deep=12,floor=2.9;"
      "box@-209:-191:1.2:1.4:-211:-189|high=1.5,floor=3.0;"
      "settle|max=6" },
    /* Nuvema Town, the player's bedroom wrecked after the first battle (the second starter battle): the tidy
     * room's south wall, bed, desk and console (2 higher), the pouffe where it was thrown, the pot knocked over
     * turned about its lying axis, the tall cabinet knocked over closed, the other one-sided faces a back, the
     * furniture set down, the thrown pouffe's shadow sheet (drawn 6.7 up) laid down by 8.25, the rug's folded
     * corner (a sheet drawn 2 over the rug) laid on the rug and given sides */
    { "m00633", rm_mesh,
      "tower@-116:-82:0.4:14:-146:-113|seal=2,mirror=-115:-83.5:0.9:7.1:-130:-118.5:-115:0,"
      "panelx=-84:-130:7:-83.6:-145:-115:1:13:1;"
      "tower@-239:-225:2.3:15:-159:-113|seal=2,band=-232:8:-114:-238:-226:-158:2.5:14.5:2.5:14.5;"
      "turned@-223.5:-209:1.5:14.5:-159:-146|rest=0,axis=0.57:0:0.82:-215.19:8:-150.84;"
      "rock@-117.5:-86.5:-3:16:-195.5:-183|cards=1,sink=0,high=1,faces=plant,shift=-0.15:-2.3,shadow=0,"
      "tip=-0.3396:0.4425:0.83:85.51:-88.5:2.8:-189.2;"
      "turned@-95:-81:-2.5:11.5:-196:-180|rest=0,axis=-0.97:0.26:0:-91.14:4.69:-188.09;"
      "box@-239:-221:0:16:-227:-196|close=1,cover=0.95;"
      "cushion@-201:-183:2:5:-161:-143|top=1,px=16,half=6.2,rad=1.2,high=4,floor=5.78;"
      "box@-210:-200:3:16:-205:-194|deep=12,floor=4.9;"
      "lower@-200:-178:6.5:7.1:-163:-141|by=8.25;"
      "fold@-202:-118:-0.1:2.1:-181:-119|rise=0.6;"
      "tower|seal=2,shade=0.85,sealmax=120;"
      "tower|seal=0,"
      "band=-110:5:-234:-240:-80:-112:-2:13.9:-2:13.9+-200:20:-234:-240:-136:-112:13.9:34.2:13.9:58.2+"
      "-110:30:-234:-136.3:-80:-112:13.9:58.2:13.9:58.2+-188:47.6:-234:-240:-136:-112:34.2:37:58.2:61+"
      "-110:59.5:-234:-136.3:-80:-112:58.2:61:58.2:61+-188:50.4:-234:-240:-136:-112:37:39.9:61:63.9+"
      "-110:62.5:-234:-136.3:-80:-112:61:63.9:61:63.9+-188:56:-234:-240:-136:-112:39.9:48:63.9:72+"
      "-110:68:-234:-136.3:-80:-112:63.9:72:63.9:72;"
      "settle|max=6" },
    /* Liberty Garden, the lighthouse room: its south wall in the north wall's concrete bands with the door over
     * the exit step, the skirting in front, the bin closed, the bed pillow a body, its headboard closed, the
     * floor cushions round seats, the furniture set down onto the floor */
    { "m00629", rm_mesh,
      "tower@-143:-129:0:10:-193:-179|seal=2;"
      "box@-151:-134:10.5:16.5:-229.15:-221.5|slab=1.5;"
      "tower@-157:-128:0.5:17.5:-234.5:-191|seal=2;"
      "cushion@-179:-156:-1.5:2.1:-193:-151|round=1,y=-1.85,half=8.5,high=6,dome=2.5,rx=11,ry=8.5,cy=12,side=23,"
      "footrow=25;"
      "tower|seal=0,"
      "band=-200:30:-236:-243:-207.8:-96:-2:62.1:-2:62.1+-200:30:-236:-159.8:-125:-96:-2:62.1:-2:62.1+"
      "-200:40:-236:-207.8:-159.8:-96:34:62.1:34:62.1+-200:80:-236:-243:-125:-96:62.1:96:62.1:96+"
      "-200:2:-233:-240:-207.8:-99:-2:6:-2:6+-200:2:-233:-159.8:-128:-99:-2:6:-2:6;"
      "settle|max=6" },
    /* N's Castle, the throne room: the throne's platform and the ramp of steps down from it are bare sheets 16
     * over the hall's floor (no west or east side: the field looks along them); their two sides, in the picture
     * of the alcove's wall they run from */
    { "m00584", rm_mesh,
      "tower|seal=0,"
      "bandx=-52:-90:40:-32:-120:-32:32:48:-1+-52:-90:40:-32:-32:-16:32:48:-1:-32:32+68:-90:40:48:-120:-32:32:48:1+"
      "68:-90:40:48:-32:-16:32:48:1:48:32" },
    /* Route 7, the chunk at (1792, 4352): the plank walkway over the long grass */
    { "m00060", rm_boardwalk, "" },
    { "m00061", rm_boardwalk, "" },                 /* Route 7, the chunk at (1792, 3840): the same walkway */
    { "m00062", rm_boardwalk, "" },                 /* Route 7, the chunk at (2304, 3840): the same walkway */
    /* Route 7, the chunk at (2304, 4352): the same walkway (the chunk also lies at (2816, 3840), with no
     * walkway there) */
    { "m00204", rm_boardwalk, "" },
    /* Route 8, the chunk at (3328, 2816): the stakes in its ponds (the water lies at 0); and the driftwood
     * trunk lying there (driftwood.c) */
    { "m00068", rm_mesh,
      "stake|y=0;"
      "driftwood|y=0" },
    { "m00069", rm_stake, "y=0" },                  /* Route 8, the chunk at (3840, 2816): the same stakes */
    /* Moor of Icirrus, the chunk at (256, 256): the same stakes (the water lies at 0); and the driftwood trunk
     * lying there (driftwood.c) */
    { "m00383", rm_mesh,
      "stake|y=0;"
      "driftwood|y=0" },
    /* Moor of Icirrus, the chunk at (256, 768): the same stakes; and the driftwood trunk lying there
     * (driftwood.c) */
    { "m00384", rm_mesh,
      "stake|y=0;"
      "driftwood|y=0" },
    /* Moor of Icirrus, the chunk at (768, 768): the same stakes; and the driftwood trunk lying there
     * (driftwood.c) */
    { "m00386", rm_mesh,
      "stake|y=0;"
      "driftwood|y=0" },
    /* Route 6, the chunk at (1792, 5376): the east side of the tree-topped ledge at x 2048, where the chunk
     * ends and the chunk east of it has nothing over z 5120..5504 (the field never looks there): a wall from
     * the ground's own profile down to -16, the lowest ground about it, in the picture of the ledge's own east
     * cliff (from a battle camera to its east the ledge floated over the sky) */
    { "m00055", rm_mesh, "tower|seal=0,stepsx=244:-160:78:252:-160:70:256:64:1:-240:-64:3:8:4:8:12" },
    /* Black City, the hall: the lamps on the counters stand 1.6 over the counter's top (their base at 12.6, the
     * counter at 11), set down onto it */
    { "m00600", rm_mesh, "settle@-256:256:10.5:28:-256:256|max=6" },
    /* Undella Town, the flower hedges by the fountain: hollow boxes whose sides' picture has a ragged
     * see-through edge; each given a solid core in its own green (hedge.c) */
    { "m00093", rm_mesh, "hedge@-226:98:-46.1:-31.9:-226:146|inset=0.5" },
    /* Undella Town, the Riches' villa: its south walls, which the map leaves out (the field looks from the
     * south; the entrance's doorway stays open), and the flowers in the vase on the table a round bunch of
     * blooms as the potted flowers are (b0_00035), not a flat card */
    { "m00546", rm_mesh,
      "tower|seal=0,"
      "band=-216:40:-200:-246:-34:16:-34:96:-34:96+-20:10:-200:-34:0:16:-34:96:-34:96+"
      "-20:10:-200:80:128:16:-34:96:-34:96+184:60:-200:128:247:16:-34:96:-34:96+-20:10:-200:0:16:88:-2:96:-2:96+"
      "-20:10:-200:16:64:88:40:96:40:96+-20:10:-200:64:80:88:-2:96:-2:96,"
      "bandx=-34:-156:30:0:16:88:-2:96:1+114:-156:30:80:16:88:-2:96:-1;"
      "rock@32:48:19.9:28:-93:-82|cards=1,sink=4,high=1,at=40.05:-87.95,bunch=flowers,front=1,top=0" },
    /* Liberty Garden, the lighthouse basement: the north faces of the two blocks either side of the passage, in
     * each block's own side picture (the map has their tops, south faces and inner sides only) */
    { "m00628", rm_mesh,
      "tower|seal=0,walllit=1,panel=-104:-160:24:-104:-64:-168:0:48+-136:-160:24:-180:-136:-168:0:48" },
    /* Mistralton City and Driftveil City, a house: its south wall in the north wall's own bands with the door
     * over the entry step, the furniture set down onto the floor */
    { "m00510", rm_mesh,
      "tower|seal=0,"
      "band=-150:1:-232:-243:-192:-112:-2:4:-2:4+-150:1:-232:-144:-93:-112:-2:4:-2:4+"
      "-150:20:-232:-243:-192:-112:4:42:4:42+-150:20:-232:-144:-93:-112:4:42:4:42+"
      "-150:20:-232:-192:-144:-112:34:42:34:42+-150:45:-232:-243:-93:-112:42:48:42:48;"
      "settle|max=6" },
    /* White Forest and Undella Town, a house: its south wall in the north wall's own bands with the door over
     * the entry step, the furniture set down onto the floor */
    { "m00508", rm_mesh,
      "tower|seal=0,"
      "band=-150:8:-234:-243:-176:-112:-2:16:-2:16+-150:8:-234:-128:-61:-112:-2:16:-2:16+"
      "-150:30:-234:-243:-176:-112:16:44:16:44+-150:30:-234:-128:-61:-112:16:44:16:44+"
      "-150:30:-234:-176:-128:-112:34:44:34:44+-150:47:-234:-243:-61:-112:44:50:44:50;"
      "settle|max=6" },
    /* Bridge Gate, the hall: its south and east walls in the north wall's own profile (band, moulding, top
     * band), the east door to the bridge open, the furniture set down */
    { "m00562", rm_mesh,
      "tower|seal=0,"
      "band=0:20:-200:-240:112:-64:0:48:0:48+0:76:-200:-240:112:-64:72:80:72:80+0:60:-192:-232:104:-72:56:64:56:64,"
      "panelz=-192:0:60:-232:104:-64:48:56:-72+-192:0:60:-232:104:-72:64:72:-64,"
      "bandx=-240:-150:20:112:-200:-160:0:48:-1+-240:-150:20:112:-112:-64:0:48:-1+"
      "-240:-150:76:112:-200:-64:72:80:-1+-232:-150:60:104:-192:-72:56:64:-1+"
      "-232:-150:60:112:-192:-72:48:56:-1:104+-232:-150:60:104:-192:-72:64:72:-1:112;"
      "settle|max=6" },
    /* Cold Storage, the Team Plasma room: its south wall in the north wall's own bands with the door over the
     * entry step, the furniture set down */
    { "m00532", rm_mesh,
      "tower|seal=0,"
      "band=-200:2:-232:-240:-208:16:0:5.3:0:5.3+-200:2:-232:-160:-128:16:0:5.3:0:5.3+"
      "-200:30:-232:-240:-208:16:5.3:64:5.3:64+-200:30:-232:-160:-128:16:5.3:64:5.3:64+"
      "-200:30:-232:-208:-160:16:40:64:40:64;"
      "settle|max=6" },
    /* The Colosseum (link battles): its south wall, which the map leaves out (the field looks from the south),
     * as the north wall's own profile about the arena's middle (z = -168): the two end stretches with their
     * slanted corners, and the middle stretch over the gate: its upper wall and cornice across, its base, slope
     * and rail only as the gate's two jambs (the gate, where the north wall has its screen, over the entry
     * mat), and the gate itself a passage 12 deep along the mat: its two side walls in the east and west walls'
     * own base, slope and rail pictures (the wall's picture is its profile by height), darker in three steps
     * toward the back, each jamb's cut end closed under the slope, a black ceiling and a black end, as the mat
     * fades to black; the east and west walls' flat south ends, which now lie inside the corners, left out */
    { "m00534", rm_mesh,
      "tower|seal=0,"
      "mirror=-249:-191:-3:55:-168:-246:-218+-113:-55:-3:55:-168:-246:-218+-193:-111:21:55:-168:-246:-218+"
      "-193:-111:-3:23:-168:-246:-218:0:-192:-184+-193:-111:-3:23:-168:-246:-218:0:-120:-112,"
      "bandx=-244:-130:2:-184:-96:-92:-2:6:1:-184:14+-244:-130:2:-184:-92:-88:-2:22:1:-184:22:0.75+"
      "-244:-130:2:-184:-88:-84:-2:22:1:-184:22:0.5+-244:-130:2:-184:-84:-80:-2:22:1:-184:22:0.25+"
      "-60:-130:2:-120:-96:-92:-2:6:-1:-120:14+-60:-130:2:-120:-92:-88:-2:22:-1:-120:22:0.75+"
      "-60:-130:2:-120:-88:-84:-2:22:-1:-120:22:0.5+-60:-130:2:-120:-84:-80:-2:22:-1:-120:22:0.25,"
      "darkz=-184:-120:-2:22:-80,darky=-184:-120:-92:-80:22,"
      "hide=-261:-243:-3:55:-112.5:-111.5:-1+-61:-43:-3:55:-112.5:-111.5:-1" },
    /* Striaton Gym, the restaurant: the booth walls, chairs and dividers closed, the teacups (flat cards) made
     * cups, the leader's room's corners, the planters' hidden sides, the dark room's half wall's north face and
     * its steps, the furniture set down */
    { "m00515", rm_mesh,
      "cup@34.33:46.46:11.15:21.65:181.6:188.23|y=10.05;"
      "cup@-156.87:-144.74:11.15:21.65:190.01:196.63|y=10.05;"
      "rock@-175.5:-158.5:8:36.5:140.5:151.5|lean=1,wrap=lathe,around=4,shadow=0,sink=0,high=1,shift=0:-2;"
      "turned@-174.5:-159.5:1.5:8.5:141.5:156.5|rest=0,round=1;"
      "rock@-193.5:-176.5:8:36.5:140.5:151.5|lean=1,wrap=lathe,around=4,shadow=0,sink=0,high=1,shift=0:-2;"
      "turned@-192.5:-177.5:1.5:8.5:141.5:156.5|rest=0,round=1;"
      "rock@46.5:63.5:8:36.5:140.5:151.5|lean=1,wrap=lathe,around=4,shadow=0,sink=0,high=1,shift=0:-2;"
      "turned@47.5:62.5:1.5:8.5:141.5:156.5|rest=0,round=1;"
      "rock@64.5:81.5:8:36.5:140.5:151.5|lean=1,wrap=lathe,around=4,shadow=0,sink=0,high=1,shift=0:-2;"
      "turned@65.5:80.5:1.5:8.5:141.5:156.5|rest=0,round=1;"
      "box@-136.5:-119.5:-0.5:16.5:79.5:127.8|close=1;"
      "box@-136.5:-119.5:-0.5:16.5:239.5:256.5|close=1;"
      "box@7.5:24.5:-0.5:16.5:79.5:127.8|close=1;"
      "box@7.5:24.5:-0.5:16.5:239.5:256.5|close=1;"
      "candle@-177.3:-158.7:19:32.4:-153.7:-140.3|y=19.1,at=-168.5:-147;"
      "candle@46.8:65.2:21:34.3:-150.6:-137.4|y=19.1,at=56:-147;"
      "turned@-194.5:-142.5:5.5:18.2:-174.5:-120.5|rest=0,round=1;"
      "turned@29.5:82.5:5.5:18.2:-174.5:-120.5|rest=0,round=1;"
      "box@-176.5:-159.5:4:31.5:-193.9:-176.9|close=2,sym=0;"
      "box@47.5:64.5:4:31.5:-193.9:-176.9|close=2,sym=0;"
      "box@-176.5:-159.5:4:31.5:-106.1:-89.1|close=2,sym=0;"
      "box@47.5:64.5:4:31.5:-106.1:-89.1|close=2,sym=0;"
      "box@-219.7:-202.7:4:31.5:-152.5:-135.5|close=2,sym=2;"
      "box@4.3:21.3:4:31.5:-152.5:-135.5|close=2,sym=2;"
      "box@-133.3:-116.3:4:31.5:-152.5:-135.5|close=2,sym=2;"
      "box@90.7:107.7:4:31.5:-152.5:-135.5|close=2,sym=2;"
      "box@-158.8:-145.2:7.2:10.3:177.9:200|close=1;"
      "box@33.2:46.8:7.2:10.3:177.9:200|close=1;"
      "tower|seal=2,shade=0.85,"
      "band=84:24:-24:76:100:-40:0:48:0:48+-196:24:-24:-212:-188:-40:0:48:0:48+44:4:134:-196:-128:120:-1:8:-1:8+"
      "44:16:134:-196:-128:120:8:24:8:24+44:26:134:-196:-128:120:24:28:24:28+44:38:134:-196:-128:120:28:48:28:48+"
      "44:4:134:16:84:120:-1:8:-1:8+44:16:134:16:84:120:8:24:8:24+44:26:134:16:84:120:24:28:24:28+"
      "44:38:134:16:84:120:28:48:28:48+44:4:134:84:100:96:-1:8:-1:8+44:16:134:84:100:96:8:24:8:24+"
      "44:26:134:84:100:96:24:28:24:28+44:38:134:84:100:96:28:48:28:48+44:4:134:-212:-196:96:-1:8:-1:8+"
      "44:16:134:-212:-196:96:8:24:8:24+44:26:134:-212:-196:96:24:28:24:28+44:38:134:-212:-196:96:28:48:28:48,"
      "bandw=-244:36:-82:-244:-196:-64:4:68:4:68+-244:70:-82:-244:-196:-64:68:72:68:72+"
      "-244:84:-82:-244:-196:-64:72:96:72:96+-244:36:-82:84:132:-64:4:68:4:68+-244:70:-82:84:132:-64:68:72:68:72+"
      "-244:84:-82:84:132:-64:72:96:72:96+100:72:-56:84:100:96:48:96:48:96+100:72:-56:-212:-196:96:48:96:48:96,"
      "bandx=100:-56:24:76:-40:-24:0:48:-1+-212:-56:24:-188:-40:-24:0:48:1+-212:44:4:-128:120:134:-1:8:1+"
      "-212:44:16:-128:120:134:8:24:1+-212:44:26:-128:120:134:24:28:1+-212:44:38:-128:120:134:28:48:1+"
      "-212:44:4:16:120:134:-1:8:-1+-212:44:16:16:120:134:8:24:-1+-212:44:26:16:120:134:24:28:-1+"
      "-212:44:38:16:120:134:28:48:-1+100:40:24:84:96:120:-1:48:-1+-212:40:24:-196:96:120:-1:48:1+"
      "100:40:24:100:-64:-40:0:48:-1+-212:40:24:-212:-64:-40:0:48:1,"
      "hide=83.5:84.5:-2:47:95.5:120.5:-1+-196.5:-195.5:-2:47:95.5:120.5:-1+99.5:100.5:-2:47:-64.5:-39.5:-1+"
      "-212.5:-211.5:-2:47:-64.5:-39.5:-1;"
      "settle|max=6,"
      "join=-176.5:-159.5:4:31.5:-193.9:-176.9+47.5:64.5:4:31.5:-193.9:-176.9+-176.5:-159.5:4:31.5:-106.1:-89.1+"
      "47.5:64.5:4:31.5:-106.1:-89.1+-219.7:-202.7:4:31.5:-152.5:-135.5+4.3:21.3:4:31.5:-152.5:-135.5+"
      "-133.3:-116.3:4:31.5:-152.5:-135.5+90.7:107.7:4:31.5:-152.5:-135.5+-194.5:-142.5:4:35:-174.5:-120.5+"
      "29.5:82.5:4:35:-174.5:-120.5" },
    /* Striaton Gym, the restaurant: the booth walls, chairs and dividers closed, the teacups (flat cards) made
     * cups, the entry room's south wall in its own walls' bands with the entrance open, the half wall's north
     * face, the steps where the rooms narrow, the furniture set down, each statue's stand and the counter whole
     * (the cap and the counter's top stayed in the air over bases the map draws without a top) */
    { "m00564", rm_mesh,
      "cup@33.94:46.06:14.41:24.92:-168.32:-161.68|y=13.05;"
      "cup@-158.06:-145.94:14.41:24.92:-168.32:-161.68|y=13.05;"
      "rock@-177.5:-160.5:8:36.5:-215.5:-204.5|lean=1,wrap=lathe,around=4,shadow=0,sink=0,high=1,shift=0:-2;"
      "turned@-176.5:-161.5:1.5:8.5:-214.5:-199.5|rest=0,round=1;"
      "rock@48.5:65.5:8:36.5:-215.5:-204.5|lean=1,wrap=lathe,around=4,shadow=0,sink=0,high=1,shift=0:-2;"
      "turned@49.5:64.5:1.5:8.5:-214.5:-199.5|rest=0,round=1;"
      "turned@30.8:49.2:2:13.6:-175.2:-156.9|rest=0,round=1;"
      "turned@-161.2:-142.8:2:13.6:-175.2:-156.9|rest=0,round=1;"
      "box@-136.5:-119.5:-0.5:16.5:-256.5:-223.5|close=1;"
      "box@7.5:24.5:-0.5:16.5:-256.5:-223.5|close=1;"
      "turned@-31.1:-16.7:1.5:26.5:-127.8:-117.9|rest=0,copies=0;"
      "turned@-95.3:-80.9:1.5:26.5:-127.8:-117.9|rest=0,copies=0;"
      "tower|seal=2,shade=0.85,"
      "band=-170:4:-217:-180:-80:-80:-1:8:-1:8+-170:4:-217:-32:68:-80:-1:8:-1:8+"
      "-170:16:-217:-180:-80:-80:8:24:8:24+-170:16:-217:-32:68:-80:8:24:8:24+-170:26:-217:-180:-80:-80:24:28:24:28+"
      "-170:26:-217:-32:68:-80:24:28:24:28+-170:38:-217:-180:-80:-80:28:48:28:48+"
      "-170:38:-217:-32:68:-80:28:48:28:48+-170:38:-217:-80:-32:-80:40:48:40:48+"
      "-170:4:-217:-180:-127.6:-232:-1:8:-1:8+-170:16:-217:-180:-127.6:-232:8:24:8:24+"
      "-170:26:-217:-180:-127.6:-232:24:28:24:28+-170:38:-217:-180:-127.6:-232:28:48:28:48+"
      "-170:4:-217:15.6:68:-232:-1:8:-1:8+-170:16:-217:15.6:68:-232:8:24:8:24+"
      "-170:26:-217:15.6:68:-232:24:28:24:28+-170:38:-217:15.6:68:-232:28:48:28:48+"
      "-170:4:-217:-196:-180:-256:-1:8:-1:8+-170:16:-217:-196:-180:-256:8:24:8:24+"
      "-170:26:-217:-196:-180:-256:24:28:24:28+-170:38:-217:-196:-180:-256:28:48:28:48+"
      "-170:4:-217:68:84:-256:-1:8:-1:8+-170:16:-217:68:84:-256:8:24:8:24+-170:26:-217:68:84:-256:24:28:24:28+"
      "-170:38:-217:68:84:-256:28:48:28:48,"
      "bandw=-180:58:-150:-180:68:-80:48:68:48:68+-180:80:-150:-180:68:-80:68:96:68:96+"
      "-180:58:-150:-196:-180:-256:48:68:48:68+-180:80:-150:-196:-180:-256:68:96:68:96+"
      "-180:58:-150:68:84:-256:48:68:48:68+-180:80:-150:68:84:-256:68:96:68:96,"
      "bandx=-180:-150:4:-127.6:-232:-217:-1:8:1+-180:-150:16:-127.6:-232:-217:8:24:1+"
      "-180:-150:26:-127.6:-232:-217:24:28:1+-180:-150:38:-127.6:-232:-217:28:48:1+"
      "-180:-150:4:15.6:-232:-217:-1:8:-1+-180:-150:16:15.6:-232:-217:8:24:-1+-180:-150:26:15.6:-232:-217:24:28:-1+"
      "-180:-150:38:15.6:-232:-217:28:48:-1+68:-168:4:68:-256:-232:-1:8:-1+68:-168:16:68:-256:-232:8:24:-1+"
      "68:-168:26:68:-256:-232:24:28:-1+68:-168:38:68:-256:-232:28:48:-1+-180:-168:4:-180:-256:-232:-1:8:1+"
      "-180:-168:16:-180:-256:-232:8:24:1+-180:-168:26:-180:-256:-232:24:28:1+-180:-168:38:-180:-256:-232:28:48:1,"
      "hide=64:69:-2:47:-256.5:-231.5:-1+-181:-176:-2:47:-256.5:-231.5:-1;"
      "settle|max=6,"
      "join=-31.1:-16.7:1.95:26.5:-127.8:-117.9+-95.3:-80.9:1.95:26.5:-127.8:-117.9+"
      "-177.5:-112.5:0.5:11.5:-125.5:-79.5" },
    /* Dreamyard: the ruin's broken walls, which the map draws from the south and the sides alone, given their north
     * side (#123); the walls, the barrels and the shadow sheets down on the ground (they end 2 to 4 over it), the trees' sheets and the thin plants left as they lie */
    { "m00279", rm_mesh, "tower|thick=3:24,seal=0;settle|max=6,feet=1,skip=16+18+19+20+28" },
    { "m00280", rm_mesh,
      "tower|thick=3:24,seal=0;"
      "settle|max=6,feet=1,skip=12+13+14+15+22,join=-192.5:-159.5:1.5:40.5:142.5:145.5+-224.5:-207.5:1.5:40.5:142.5:145.5" },
    { "m00281", rm_mesh, "tower|thick=3:24,seal=0;settle|max=6,feet=1,skip=4+14+15+16+19" },
    { "m00282", rm_mesh, "tower|thick=3:24,seal=0;settle|max=6,feet=1,skip=11+12+13+16+20" },
    /* Castelia Gym: the honeycomb's thick walls given their other side over their top band, one-sided faces a
     * back */
    { "m00540", rm_mesh, "tower|thick=3:24,seal=2,shade=0.85" },
    /* Castelia Gym: the honeycomb's thick walls given their other side over their top band, one-sided faces a
     * back */
    { "m00539", rm_mesh, "tower|thick=3:24,seal=2,shade=0.85" },
    /* Castelia Gym: the honeycomb's thick walls given their other side over their top band, one-sided faces a
     * back */
    { "m00538", rm_mesh, "tower|thick=3:24,seal=2,shade=0.85" },
    /* Nacrene Gym, the library: its south wall and the entry corridor's walls in the side wall's panels, the
     * entrance open; the shelves, desks, book piles and statue stands closed; each statue's stand set down
     * whole (the map draws its base without a top, its plate 1 before it and its cap as parts of their own: set
     * down part by part, the base went to the floor and the cap stayed in the air) */
    { "m00518", rm_mesh,
      "box@-192.5:-127.5:-0.5:65.5:-120.5:-87.5|close=1;"
      "box@-192.5:-127.5:-0.5:65.5:7.5:40.5|close=1;"
      "box@-80.5:-15.5:-0.5:65.5:7.5:40.5|close=1;"
      "box@-228.5:-163.5:-0.5:14.5:103.5:120.5|close=1,cover=0.1;"
      "box@-228.5:-211.5:-0.5:14.5:119.5:144.5|close=1,cover=0.1;"
      "box@-44.5:24.5:-0.5:14.5:103.5:120.5|close=1,cover=0.1;"
      "box@-44.5:-27.5:-0.5:14.5:119.5:144.5|close=1,cover=0.1;"
      "box@-215.3:-205:14.7:23.3:106.1:117.9|close=1,cover=0.1;"
      "box@-225.8:-215.7:23.3:31.9:108.5:120.3|close=1,cover=0.1;"
      "box@-225.8:-215.7:14.4:23:108.5:120.3|close=1,cover=0.1;"
      "box@-203.5:-193.4:14.4:23:106.5:118.3|close=1,cover=0.1;"
      "turned@-160.5:-143.5:2.5:20.5:187:200.5|rest=0,copies=0;"
      "turned@-64.5:-47.5:2.5:20.5:187:200.5|rest=0,copies=0;"
      "tower|seal=2,shade=0.85,sealmax=120,"
      "bandw=-240:24:-156:-240:-160:144:0:48:0:48+-240:72:-156:-240:-160:144:48:96:48:96+"
      "-240:24:-156:-48:32:144:0:48:0:48+-240:72:-156:-48:32:144:48:96:48:96+-240:24:-156:-160:-128:224:0:48:0:48+"
      "-240:24:-156:-80:-48:224:0:48:0:48+-240:72:-156:-160:-128:224:48:96:48:96+"
      "-240:72:-156:-80:-48:224:48:96:48:96+-240:72:-156:-128:-80:224:48:96:48:96,"
      "bandx=-240:-156:24:-160:144:224:0:48:1+-240:-156:72:-160:144:224:48:96:1+-240:-156:24:-48:144:224:0:48:-1+"
      "-240:-156:72:-48:144:224:48:96:-1+-240:-156:24:-128:224:240:0:48:1+-240:-156:24:-80:224:240:0:48:-1;"
      "settle|max=6,join=-160.5:-143.5:3.5:20.5:187:200.5+-64.5:-47.5:3.5:20.5:187:200.5" },
    /* Nacrene Gym, the leader's room: its south wall either side of the stairwell and the stairwell's walls, in
     * the side wall's panels */
    { "m00552", rm_mesh,
      "tower|seal=2,shade=0.85,sealmax=120,"
      "bandw=-240:24:-56:-240:-180:16:0:48:0:48+-240:72:-56:-240:-180:16:48:96:48:96+"
      "-240:24:-56:-156:-96:16:0:48:0:48+-240:72:-56:-156:-96:16:48:96:48:96+-240:24:-56:-180:-176:16:32:48:32:48+"
      "-240:72:-56:-180:-176:16:48:96:48:96+-240:24:-56:-160:-156:16:32:48:32:48+"
      "-240:72:-56:-160:-156:16:48:96:48:96,"
      "bandx=-240:-56:72:-176:16:68:32:96:1+-240:-56:72:-160:16:68:32:96:-1;"
      "settle|max=6" },
    /* Castelia Gym: the honeycomb's thick walls given their other side over their top band, one-sided faces a
     * back */
    { "m00519", rm_mesh, "tower|thick=3:24,seal=2,shade=0.85" },
    /* Nimbasa Gym: one-sided faces a back (the sparkle cards, the rails' undersides) */
    { "m00520", rm_mesh, "tower|seal=2,shade=0.85" },
    /* Nimbasa Gym: one-sided faces a back (the sparkle cards, the rails' undersides) */
    { "m00548", rm_mesh, "tower|seal=2,shade=0.85" },
    /* Nimbasa Gym: one-sided faces a back (the sparkle cards, the rails' undersides) */
    { "m00549", rm_mesh, "tower|seal=2,shade=0.85" },
    /* Nimbasa Gym: one-sided faces a back (the sparkle cards, the rails' undersides) */
    { "m00550", rm_mesh, "tower|seal=2,shade=0.85" },
    /* Nimbasa Gym, a switch's pad: its rings a stepped plate, the button standing up with its sides */
    { "ogym04_switch", rm_plate, "y=-1.7,rise=0:1.5:9:99+0:3.5:0:9+1:2.5" },
    /* Nimbasa Gym, a coaster rail: one-sided faces a back (its underside) */
    { "ogym04_rail_01", rm_tower, "seal=2,shade=0.85" },
    /* Nimbasa Gym, a coaster rail: one-sided faces a back (its underside) */
    { "ogym04_rail_02", rm_tower, "seal=2,shade=0.85" },
    /* Nimbasa Gym, a coaster rail: one-sided faces a back (its underside) */
    { "ogym04_rail_03", rm_tower, "seal=2,shade=0.85" },
    /* Nimbasa Gym, a coaster rail: one-sided faces a back (its underside) */
    { "ogym04_rail_04", rm_tower, "seal=2,shade=0.85" },
    /* Driftveil Gym: the walkways slabs (their north sides and undersides), the cones' two missing sides, the
     * pit's south wall (its north wall turned round), and the three cones with their pads set down onto the
     * walkways (the map draws each cone and its blue pad 3 units over its walkway, which the field's steep
     * camera hides; the battle laid the flat pad on the walkway and left the cone in the air over it) */
    { "m00524", rm_mesh,
      "tower|seal=0,mirrorlit=1,"
      "mirror=-160:129:471:481:120+-160:129:631:641:120+-160:129:791:801:120+-160:129:471:481:56+"
      "-160:129:631:641:56+-160:129:791:801:56+-55:-40:642:660:121+1:16:642:660:121+52:64:802:820:57+"
      "-146:130:330:1020:154:28:50,"
      "under=632:-144:128:48:64+632:-144:128:112:128+792:-144:128:48:64+792:-144:128:112:128+632:-144:-128:48:128+"
      "472:-144:-32:48:64+472:16:128:48:64+472:-144:48:112:128,"
      "two=-146:130:469:480.1+-146:130:629:640.1+-146:130:789:800.1;"
      "settle|max=3" },
    /* Driftveil Gym, a lift: its north side, its posts' and arrow signs' backs (the fronts turned round) and
     * its underside */
    { "orif_anim01", rm_tower,
      "seal=0,mirrorlean=7:25.5:3.6:-0.153846,mirror=-41:41:-29:0.5:0+-41:41:7:25.5:-21.8:-25:-15,"
      "wall=-38:-38:-26:-24:0:26+38:26:38:-24:0:26,under=-28,"
      "snap=-37:8.23:-16.682:-17.266+-27:8.23:-16.682:-17.266+-32:24.972:-19.633:-19.842+27:23.988:-19.46:-19.69+"
      "37:23.988:-19.46:-19.69+32:7.245:-16.509:-17.115" },
    /* Driftveil Gym, the railed lift: the same, its posts and arrows 14 nearer its middle (x -24..-12 and
     * 12..24); and on both, each arrow's three outer corners set onto its post's leaning face (the model holds
     * them 0.2 to 0.6 off it, open behind: seen from the side the hall showed between arrow and post), and the
     * arrows' copies on the posts' backs laid on the upright back (turned round about a plane they leaned 2.3
     * off it at the foot) */
    { "omainrif_anim01", rm_tower,
      "seal=0,mirrorlean=7:25.5:3.6:-0.153846,mirror=-41:41:-29:12.5:0+-41:41:7:25.5:-21.8:-25:-15,"
      "wall=-24:-24:-12:-24:0:26+24:12:24:-24:0:26,under=-28,"
      "snap=-23:8.23:-16.682:-17.266+-13:8.23:-16.682:-17.266+-18:24.972:-19.633:-19.842+13:23.988:-19.46:-19.69+"
      "23:23.988:-19.46:-19.69+18:7.245:-16.509:-17.115" },
    /* Driftveil Gym, the bulkhead far down the pit: one-sided faces a back */
    { "okakuheki_anim01", rm_tower, "seal=2,shade=0.85" },
    /* Mistralton Gym: the arrow plates before the cannons raised plates with sides (the map lays them flat on
     * the floor) */
    { "m00525", rm_mesh, "plate|pad=1,relief=0.4,shade=0.7,vband=0.5:1" },
    /* Mistralton Gym: the arrow plates before the cannons raised plates with sides (the map lays them flat on
     * the floor); the entrance statues' pedestals get their north side (the south one turned round), their
     * emblems seen from both sides */
    { "m00565", rm_mesh,
      "plate|pad=1,relief=0.4,shade=0.7,vband=0.5:1;"
      "tower@-52:36:-1:54:-218:-198|seal=0,mirror=-48:32:-0.5:26.5:-208,two=-52:36:27:54" },
    /* Icirrus Gym, a turning platform (its gears, post and lever): every face seen from both sides (the post's
     * cap, the knob's rim and the small gear's teeth are drawn from one side only) */
    { "oice_karakuri_01", rm_tower, "seal=0,two=-400:400:-400:400" },
    /* Icirrus Gym, the other turning platform: the same */
    { "oice_karakuri_02", rm_tower, "seal=0,two=-400:400:-400:400" },
    /* Icirrus Gym, a floor switch: the same (its frame's foot on one side) */
    { "oswich", rm_tower, "seal=0,two=-400:400:-400:400" },
    /* Icirrus Gym: the snowy rocks (leaning cards drawn into the room, a row of them one long card) each a body */
    { "m00527", rm_mesh, "rock|lean=1,split=1,shadow=0,trim=1" },
    /* Icirrus Gym: the snowy rocks (leaning cards drawn into the room, a row of them one long card) each a body */
    { "m00605", rm_mesh, "rock|lean=1,split=1,shadow=0,trim=1" },
    /* Icirrus Gym: the snowy rocks (leaning cards drawn into the room, a row of them one long card) each a
     * body; the two ice pedestals by the entrance get their north side, their emblems are seen from both sides */
    { "m00606", rm_mesh,
      "rock|lean=1,split=1,shadow=0,trim=1;"
      "tower@-18:68:-1:36:188:210|seal=0,backz=-15:-1:-0.5:15.5:193+49:63:-0.5:15.5:193,two=-18:68:15.5:36" },
    /* Icirrus Gym: the snowy rocks (leaning cards drawn into the room, a row of them one long card) each a body */
    { "m00607", rm_mesh, "rock|lean=1,split=1,shadow=0,trim=1" },
    /* Dragonspiral Tower, the pool floor: the south walls the map leaves out, along the floor's own outline in
     * the bands of the north and west walls; the way out stays open */
    { "m00378", rm_mesh,
      "tower|seal=0,"
      "band=-106:8:-160:64:176:112:0:16:0:16+-106:8:-160:-64:-48:208:0:16:0:16+-106:8:-160:0:64:208:0:16:0:16+"
      "-106:40:-160:64:176:112:16:64:16:64+-106:40:-160:-64:-48:208:16:64:16:64+-106:40:-160:0:64:208:16:64:16:64+"
      "-106:72:-160:64:176:112:64:80:64:80+-106:72:-160:-64:-48:208:64:80:64:80+-106:72:-160:0:64:208:64:80:64:80,"
      "bandx=-176:0:8:0:208:240:0:16:-1+-176:0:8:64:112:208:0:16:-1+-176:0:8:-64:160:208:0:16:1+"
      "-176:0:8:-48:208:240:0:16:1+-176:0:40:0:208:240:16:64:-1+-176:0:40:64:112:208:16:64:-1+"
      "-176:0:40:-64:160:208:16:64:1+-176:0:40:-48:208:240:16:64:1+-176:0:72:0:208:240:64:80:-1+"
      "-176:0:72:64:112:208:64:80:-1+-176:0:72:-64:160:208:64:80:1+-176:0:72:-48:208:240:64:80:1" },
    /* Dragonspiral Tower, the fallen pillars' floor: the south walls the map leaves out, along the floor's own
     * outline in the bands of the north and west walls; the stairs' way in stays open */
    { "m00407", rm_mesh,
      "tower|seal=0,"
      "band=-176:8:-168:-208:-144:112:0:16:0:16+-176:8:-168:128:176:112:0:16:0:16+"
      "-176:8:-168:-144:-64:128:0:16:0:16+-176:8:-168:48:128:128:0:16:0:16+-176:8:-168:-64:-32:144:0:16:0:16+"
      "-176:8:-168:16:48:144:0:16:0:16+-176:32:-168:-208:-144:112:16:48:16:48+-176:32:-168:128:176:112:16:48:16:48+"
      "-176:32:-168:-144:-64:128:16:48:16:48+-176:32:-168:48:128:128:16:48:16:48+"
      "-176:32:-168:-64:-32:144:16:48:16:48+-176:32:-168:16:48:144:16:48:16:48+"
      "-176:80:-168:-208:-144:112:48:112:48:112+-176:80:-168:128:176:112:48:112:48:112+"
      "-176:80:-168:-144:-64:128:48:112:48:112+-176:80:-168:48:128:128:48:112:48:112+"
      "-176:80:-168:-64:-32:144:48:112:48:112+-176:80:-168:16:48:144:48:112:48:112+"
      "-176:120:-168:-208:-144:112:112:128:112:128+-176:120:-168:128:176:112:112:128:112:128+"
      "-176:120:-168:-144:-64:128:112:128:112:128+-176:120:-168:48:128:128:112:128:112:128+"
      "-176:120:-168:-64:-32:144:112:128:112:128+-176:120:-168:16:48:144:112:128:112:128,"
      "bandx=176:-28:8:24:144:160:0:16:-1+176:-28:8:48:128:144:0:16:-1+176:-28:8:128:112:128:0:16:-1+"
      "176:-28:8:-144:112:128:0:16:1+176:-28:8:-64:128:144:0:16:1+176:-28:8:-40:144:160:0:16:1+"
      "176:-28:32:24:144:160:16:48:-1+176:-28:32:48:128:144:16:48:-1+176:-28:32:128:112:128:16:48:-1+"
      "176:-28:32:-144:112:128:16:48:1+176:-28:32:-64:128:144:16:48:1+176:-28:32:-40:144:160:16:48:1+"
      "176:-28:80:24:144:160:48:112:-1+176:-28:80:48:128:144:48:112:-1+176:-28:80:128:112:128:48:112:-1+"
      "176:-28:80:-144:112:128:48:112:1+176:-28:80:-64:128:144:48:112:1+176:-28:80:-40:144:160:48:112:1+"
      "176:-28:120:24:144:160:112:128:-1+176:-28:120:48:128:144:112:128:-1+176:-28:120:128:112:128:112:128:-1+"
      "176:-28:120:-144:112:128:112:128:1+176:-28:120:-64:128:144:112:128:1+176:-28:120:-40:144:160:112:128:1" },
    /* Dragonspiral Tower, the third floor: the west ledge and its ramp seen from both sides (their undersides,
     * from the walkway under them); and a wall under each walk surface edge that ends in the air (skirt.c) */
    { "m00408", rm_mesh,
      "tower@-256:-113:215:306:-76:214|seal=0,two=-256:-113:215:306;"
      "skirt" },
    /* Shopping Mall Nine: what stands inside the room (stair sides, fences, benches, planters, counters) gets a
     * back on its one-sided faces, the outer walls stay open from outside; a south wall as the east wall is
     * made (its lower band, its window band and the glass behind it, and its upper wall to the room's height,
     * 192), the entrance kept open; the things drawn over the shop counters (a register, a shelf) set down onto
     * them, each counter whole (its top stayed in the air over its base, which the map draws without a top) and
     * each register with the handset on it */
    { "m00535", rm_mesh,
      "tower@-172:157:-30:200:-244:190|seal=2,shade=0.85;"
      "tower|seal=0,"
      "panel=160:100:20:-176:-32:192:-4:44+160:100:20:16:160:192:-4:44+165:100:80:-176:160:192:44:110+"
      "168:100:80:-176:160:195:32:112.8+160:100:150:-176:160:192:112.8:192;"
      "settle@-176:160:40:110:-250:192|max=8,"
      "join=54.5:127.5:49.5:60.5:-143.5:-100.5+-137.5:-64.5:49.5:60.5:-143.5:-100.5+"
      "56.2:64.8:60.5:72.3:-141.7:-128.3+-80.8:-72.2:60.5:72.3:-141.7:-128.3" },
    /* Dragonspiral Tower, the fourth floor: its ramps and door landings are sheets alone: a wall under each of
     * their open edges, down to the pit, in the blocks' own sides */
    { "m00409", rm_mesh, "skirt" },
    /* Dragonspiral Tower, the fifth floor: the same walls under its ramps and landings */
    { "m00410", rm_mesh, "skirt" },
    /* Dragonspiral Tower, the sixth floor: the stairs fading down by the south wall seen from both sides; and a
     * wall under each walk surface edge that ends in the air (skirt.c) */
    { "m00411", rm_mesh,
      "tower@-89:113:-105:49:111:225|seal=0,two=-89:113:-105:49;"
      "skirt" },
    /* Dragonspiral Tower, the top floor: the side of the stairs down seen from both sides; and a wall under
     * each walk surface edge that ends in the air (skirt.c) */
    { "m00412", rm_mesh,
      "tower@-113:-63:-48:1:111:161|seal=0,two=-113:-63:-48:1;"
      "skirt" },
    /* Opelucid City, a house's ground floor: the south wall the map leaves out, where the side walls end, in
     * the north wall's two bands; the doorway under its lintel is the black of the wall ends, flush with the
     * wall (as the field shows the way out) */
    { "m00531", rm_mesh,
      "tower|seal=0,"
      "band=-120:32:-200:-176:-128:-32:0:64:0:64+-120:32:-200:-80:-16:-32:0:64:0:64+"
      "-120:80:-200:-176:-128:-32:64:96:64:96+-120:80:-200:-80:-16:-32:64:96:64:96+"
      "-120:52:-200:-128:-80:-32:40:64:40:64+-120:80:-200:-128:-80:-32:64:96:64:96+"
      "-184:32:-32:-128:-80:-32:0:40:0:40" },
    /* Opelucid City, a house's upper floor: the dining table's north side, its runners' north ends and its
     * underside (the map has its south half; from the north its top floated); the south wall the map leaves
     * out, where the side walls end, in the north wall's two bands */
    { "m00572", rm_mesh,
      "tower@-132:-76:0.5:12:-100:-60|seal=0,mirrorlit=1,mirror=-128:-80:5:11:-80+-126:-81:1:5:-78.5,"
      "under=5:-128:-80:-96:-64;"
      "tower|seal=0,band=-76:30:-200:-178:-14:-32:-2:62:-2:62+-76:78:-200:-178:-14:-32:62:94:62:94" },
    /* Opelucid Gym, the south-west quarter: the hall's south wall, which the map leaves out, in the west wall's
     * picture; the entrance walkway's doorway stays open; the four statues by that walkway given their north
     * faces (their south ones turned round) and the walkway's cross bar its north side, in its south side's
     * picture; the dragon crest over each of the two front statues (one cut-out picture leaning back) kept as
     * it leans and given a plaque's thickness, its rim along its own outline */
    { "m00615", rm_mesh,
      "tower|seal=0,"
      "panel=-256:0:60:-256:160:32:-176:296+-256:0:60:208:256:32:-176:296+-256:0:60:160:208:32:-176:0+"
      "-256:0:60:160:208:32:48:296,"
      "mirror=143:225:-5:29:-104:-113:-95+143:225:-5:29:26:17:35,band=120:-8:-112:112:304:-160:-16:0:-16:0;"
      "box@141:163:31:53:-111:-99|slab=2,outline=1;"
      "box@205:227:31:53:-111:-99|slab=2,outline=1" },
    /* Opelucid Gym, the south-east quarter: the hall's south wall, which the map leaves out, in the east wall's
     * picture */
    { "m00616", rm_mesh, "tower|seal=0,panel=196:0:60:-256:196:32:-176:296" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00295", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=0:48,"
      "edgekeep=-152:-104:56:104+104:152:-168:-120+120:168:120:168+-177:-95:-65:17+-33:49:-49:33" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00296", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=0:51,"
      "edgekeep=152:200:-200:-152+40:88:-200:-152+24:72:40:88+127:209:-33:49" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00297", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=0:50,"
      "edgekeep=-56:-8:-152:-104+-136:-88:-152:-104+-113:-31:63:145+-33:49:-81:1" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00298", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=0:51,"
      "edgekeep=-24:24:-184:-136+-104:-56:-184:-136+-161:-79:79:161+-225:-143:-49:33+-81:1:31:113+15:97:111:193" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00299", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=0:50,"
      "edgekeep=-72:-24:-168:-120+-168:-120:-168:-120+-145:-63:47:129" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00312", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=24:122,edgekeep=-152:-104:-152:-104+88:136:8:56" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00313", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=0:112,edgekeep=-120:-72:-136:-88+136:216:120:168" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00314", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=0:57,"
      "edgekeep=-72:-24:-152:-104+-168:-120:-56:-8+-264:-216:-152:-104+-72:-24:-152:-104+-168:-120:-56:-8+"
      "-264:-216:-152:-104+-72:-24:-152:-104+-168:-120:-56:-8+-264:-216:-152:-104+-72:-24:-152:-104+"
      "-168:-120:-56:-8+-264:-216:-152:-104,"
      "snap=-137:41:-22.08:-48.02+-137:41:-17.98:-43.8+-167:41:-22.08:-48.02+-167:41:-17.98:-43.8+"
      "-168:41:-17.98:-43.8+-168:41:-9.78:-35.41+-136:41:-17.98:-43.8+-136:41:-9.78:-35.41+-128:41:-22.08:-48.02+"
      "-128:41:-15.98:-41.8+-176.03:41:-22.08:-48.02" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00315", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=0:57,"
      "edgekeep=-72:-24:-152:-104+-264:-216:-152:-104+-72:-24:-152:-104+-264:-216:-152:-104+-72:-24:-152:-104+"
      "-264:-216:-152:-104+-72:-24:-152:-104+-264:-216:-152:-104+-72:-24:-152:-104+-264:-216:-152:-104+"
      "-72:-24:-152:-104+-264:-216:-152:-104" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00316", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=0:57,"
      "edgekeep=-168:-120:-248:-200+-264:-216:-152:-104+-168:-120:-248:-200+-264:-216:-152:-104" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00317", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=0:57,"
      "edgekeep=-168:-120:-248:-200+-72:-24:-152:-104+-168:-120:-248:-200+-72:-24:-152:-104" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00318", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=-1:58,"
      "edgekeep=-264:-216:-152:-104+-72:-24:-152:-104+-168:-120:-248:-200" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00319", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=-1:58,edgekeep=-8:40:168:216,"
      "snap=-7.98:41:206.02:180.2+-7.98:41:214:188.61+24.02:41:206.02:180.2+24.02:41:214:188.61+23.02:41:202:176+"
      "23.02:41:206.02:180.2+-6.98:41:202:176+-6.98:41:206.02:180.2+32:41:202:176+32:41:208.02:182.2+"
      "-16:41:202:176+32:57:264:234" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00321", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=112:48,edgekeep=152:200:120:168+-120:-72:-152:-104" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00322", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=-2:48,edgekeep=-104:-56:40:88+-56:-8:152:200" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00323", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=-2:48,edgekeep=-104:-56:40:88+-24:24:40:88" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00324", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=-2:48,edgekeep=-104:-56:40:88+-24:24:40:88" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00325", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=-2:48,edgekeep=-72:-24:-40:8+8:56:-40:8" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00326", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=-2:48,edgekeep=-72:-24:-40:8+8:56:-40:8" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00327", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=-2:48,edgekeep=-72:-24:-40:8+8:56:-40:8" },
    /* Relic Castle: the walls' other side over their top band, the floor's open edges walled in the room's own
     * wall picture with the doors kept open, one-sided faces a back */
    { "m00328", rm_mesh,
      "tower|thick=3:24,seal=2,shade=0.85,edgewalls=-2:48,edgekeep=-24:24:72:120+24:72:-56:-8,"
      "snap=7.02:38:104:79.99+7.02:38:108.16:84.21+-22.98:38:104:79.99+-22.98:38:108.16:84.21+16.02:38:104:79.99+"
      "16.02:38:110:86.21+-32.02:38:104:79.99+-23.98:38:108.16:84.21+-23.98:38:116.38:92.6+8.02:38:108.16:84.21+"
      "8.02:38:116.38:92.6" },
    /* Castelia City, an office floor with glass partitions: its south wall a glass wall as the city's glass
     * towers have, the side walls' windows in two rows over the wainscot, the sky behind; the furniture set
     * down */
    { "m00507", rm_mesh,
      "tower|seal=2,shade=0.85,"
      "bandw=-245:6:-86:-248:-24.5:-16:-2:14:-2:14+-248:40:-86:-248:-24.5:-16:14:54:14:54:-8+"
      "-248:40:-86:-248:-24.5:-16:54:94:54:94:32+-250:40:-156:-254:-18.5:-10:-2:94:-2:94;"
      "settle|max=6" },
    /* Castelia City, an office floor (the elevator in the middle): its south wall a glass wall as the city's
     * glass towers have, the side walls' windows in two rows floor to ceiling, the sky behind; the furniture
     * set down */
    { "m00499", rm_mesh,
      "tower|seal=2,shade=0.85,"
      "bandw=-248:18:-86:-248:-24.5:-16:-2:7.8:-2:7.8:-16+-248:36:-86:-248:-24.5:-16:7.8:34:7.8:34:-16+"
      "-248:56:-86:-248:-24.5:-16:34:46:34:46:-16+-248:18:-86:-248:-24.5:-16:46:55.8:46:55.8:32+"
      "-248:36:-86:-248:-24.5:-16:55.8:82:55.8:82:32+-248:56:-86:-248:-24.5:-16:82:94:82:94:32+"
      "-254:40:-156:-254:-18.5:-10:-2:94:-2:94;"
      "settle|max=6" },
    /* Striaton Gym, the fire curtain: drawn from the front only, its back in its own pixels */
    { "ogym01_c_f", rm_tower, "seal=2,shade=0.85" },
    { "ogym01_c_w", rm_tower, "seal=2,shade=0.85" },/* Striaton Gym, the water curtain: the same */
    { "ogym01_c_l", rm_tower, "seal=2,shade=0.85" },/* Striaton Gym, the leaf curtain: the same */
    /* Castelia Gym, a closed door (the plate puzzle's gates): alike from both sides: its bars and finials again
     * behind the glowing panel, the panel, bars and finials seen from both sides */
    { "oc03_wall1s", rm_tower, "seal=0,twofirst=1,two=-33:33:-1:69,mirror=-33:33:-1:69:-4.5:-2.5:0.5" },
    { "oc03_pole1", rm_tower, "seal=2,shade=0.85" },/* Castelia Gym, a door post: the same */
    { "oc03_pole2", rm_tower, "seal=2,shade=0.85" },/* Castelia Gym, a door post: the same */
    /* Nacrene Gym, the sliding bookshelf (the puzzle): its back in its front's books, as the library's other
     * shelves */
    { "obook_anim01", rm_box, "close=1,in=-32.5:32.5:0.5:65.5:-16.5:16.5" },
    /* four double street lamps (Village Bridge): each lamp's back its front mirrored about its post, the glows
     * seen from both sides */
    { "b1_00286", rm_tower, "two=-25:265:74:114,mirror=-20:260:0:96:0:-30:30+-20:260:0:96:112:82:142" },
    /* double street lamp (Village Bridge): its back the front mirrored about the post, the glow seen from both
     * sides */
    { "b1_00303", rm_tower, "two=-25:25:74:114,mirror=-20:20:0:96:0" },
    /* sand pile and falling sand (Relic Castle): seen from both sides */
    { "b0_00071", rm_tower, "two=-9999:9999:-9999:9999" },
    /* hanging cable (Driftveil Gym): seen from both sides */
    { "b0_00101", rm_tower, "two=-9999:9999:-9999:9999" },
    /* platform machine (Pokemon League): seen from both sides */
    { "b0_00117", rm_tower, "two=-9999:9999:-9999:9999" },
    { "b0_00123", rm_tower, "two=-9999:9999:-9999:9999" },/* sparkles (Pokemon League): seen from both sides */
    /* stand and round machine (Pokemon League): seen from both sides */
    { "b0_00124", rm_tower, "two=-9999:9999:-9999:9999" },
    /* light beam (Pokemon League): seen from both sides */
    { "b0_00128", rm_tower, "two=-9999:9999:-9999:9999" },
    { "b1_00239", rm_tower, "two=-9999:9999:-9999:9999" },/* sparkles: seen from both sides */
    { "b1_00294", rm_gate, "depth=2" },             /* barred gate, grey (Pokemon League plaza) */
    { "b0_00005", rm_turned, "" },                  /* table (living rooms, laboratories): its back edge and back legs */
    { "b0_00092", rm_turned, "" },                  /* cardboard box: its north side */
    { "b0_00060", rm_backwall, "" },                /* container (Cold Storage): its far end */
    /* gym front building (Striaton): its back wears its side's bands, no openings */
    { "b1_00016", rm_building, "src=east,plain=-3,flat=1,near=20" },
    { "b1_00018", rm_building, "wall=0" },          /* no battle place behind it: its roof and small pieces only */
    /* kiln (Dreamyard): its back is its brick side, leaning as the sides do */
    { "b1_00030", rm_building, "src=east,span=-17:17,near=30,far=30,fit=1,roof=0" },
    /* warehouse (Cold Storage): its front without the two doors and the plate */
    { "b1_00039", rm_building, "erase=-48:42:2:51,plain=46" },
    { "b1_00045", rm_building, "wall=0" },          /* no battle place behind it: its roof and small pieces only */
    { "b1_00046", rm_building, "wall=0" },          /* no battle place behind it: its roof and small pieces only */
    /* house (Driftveil): its front without the door, its posts and the sign over it */
    { "b1_00049", rm_building, "erase=-23:7:2:34+-20:20:34:44,plain=22" },
    { "b1_00090", rm_building, "wall=0" },          /* no battle place behind it: its roof and small pieces only */
    { "b1_00100", rm_building, "wall=0" },          /* no battle place behind it: its roof and small pieces only */
    { "b1_00122", rm_building, "wall=0" },          /* no battle place behind it: its roof and small pieces only */
    /* stone tower (Route 8): its back is its side */
    { "b1_00146", rm_building, "src=east,span=-108:46,near=20,roof=0,twosided=1" },
    { "b1_00148", rm_building, "wall=0" },          /* no battle place behind it: its roof and small pieces only */
    { "b1_00161", rm_building, "wall=0" },          /* no battle place behind it: its roof and small pieces only */
    { "b1_00169", rm_building, "wall=0" },          /* no battle place behind it: its roof and small pieces only */
    /* hut on posts (Abundant Shrine): its front with planks in place of the doors; no walls under the side
     * eaves, its own sides stand set in; those carried up to the roof (the gap over them showed the inside) */
    { "b1_00177", rm_building,
      "erase=-9.8:9.8:25:43,plain=-10.6,foot=20,roof=0,twosided=1,sides=0,over=0,eaves=1" },
    /* stone huts (Village Bridge): plain stone, no windows at the back */
    { "b1_00243", rm_building, "at=100,erase=-33:33:2:37,plain=34.4,roof=0" },
    { "b0_00019", rm_plant, "" },                   /* potted plant */
    { "b0_00020", rm_turned, "rest=0,even=1" },     /* bin (the houses): its back the front turned half round */
    /* flowers in a pot: a round bunch of blooms, its south the picture */
    { "b0_00035", rm_plant, "centre=1,bunch=flowers,front=1,top=0,roundpot=1" },
    /* statue: the sprite a little thick, its back the creature's stone back */
    { "b0_00079", rm_sprite,
      "split=52526A,soften=7B7B7B,back=one,slab=2,dome=2,relief=statue,keep=DEE6E6:2:4,"
      "recolor=FFFFFF:B4B4A4+DEE6E6:B4B4A4+7B7B7B:B4B4A4,"
      "part=6:9:0.5:0+10:4:0.5:1+10:15:0.5:1+15:6:0.4:1+15:13:0.4:1+13:9:0.4:0" },
    { "b1_00290", rm_turned, "rest=0" },            /* bell arch (Celestial Tower) */
    /* blue door of the red-roofed wooden house (Route 7): its back and west side, the front turned half round */
    { "b1_00259", rm_turned, "rest=0" },
    /* television: the screen and the stand each closed with a plain back */
    { "b0_00002", rm_turned, "rest=0,copies=0,plainback=1" },
    /* cupboard, wood: a plain back, its side's middle column */
    { "b0_00011", rm_building, "src=east,flat=1,roof=0,small=0,shade=0.9" },
    { "b0_00012", rm_backwall, "" },                /* cupboard, green: a plain back panel in its side's material */
    { "b0_00015", rm_backwall, "" },                /* bookshelf: a plain back panel in its side's material */
    /* kitchen counter: back and corner, the sink's wall, the tap and the stove standing up */
    { "b0_00017", rm_counter, "lift=0:0:0.35:0.43:1.2:2+0.55:0.07:1:0.49:0.5" },
    /* fridge: a plain back, its side's middle column */
    { "b0_00018", rm_building, "src=east,flat=1,roof=0,small=0,shade=0.9" },
    { "b0_00081", rm_backwall, "" },                /* server cabinet, black: a plain back panel in its side's material */
    { "b0_00082", rm_backwall, "" },                /* server cabinet, grey: a plain back panel in its side's material */
    { "b0_00086", rm_backwall, "" },                /* vending machine: a plain back panel in its side's material */
    { "b0_00126", rm_backwall, "" },                /* lockers: a plain back panel in its side's material */
    /* Pokemon Center: its front with windows where the door and the sign are */
    { "b1_00000", rm_building,
      "roof=0,near=40,far=40,plain=-45,erase=-24:0:2:29:-26+0:24:2:29:26+-60:60:29:45+-13:0:45:70:-26+0:13:45:70:26" },
    /* house with a blue roof: its gable front without the door, its awning and the window */
    { "b1_00005", rm_building,
      "roof=0,over=0,rim=1,valley=1,near=30,far=4,plain=7,fill=1,filltop=38,period=6,"
      "keep=-30:-23:2:40+21.5:28:2:40+-25.5:23.5:39.5:45+-14.5:-4:46:57.5" },
    /* tan stone hall, blue roof: its side's stone and windows at the back */
    { "b1_00011", rm_building,
      "src=east,atleast=45,roof=0,over=0,rim=1,rimat=21,groundwalls=1,ledge=1,gable=-17:-13:13:17:93.6:95.2:2,"
      "fill=1,plain=-9,filltop=74,period=8,keep=-7:11.5:12:66+-39:21:74:82,"
      "spans=-46:-17:17:-12+17:46:17:-12+-17:17:19.5:-14.5" },
    /* brick warehouse with an outside stair: its side's brick at the back */
    { "b1_00013", rm_building,
      "src=east,span=20:-46,roof=0,over=0,rim=1,rimat=22,rimdrop=6,groundwalls=1,twin=38:40,plain=0,"
      "erase=-35:5:28:72,door=20:-34:-12:39:58:0.083:0.002:0.155:0.65" },
    /* brick warehouse, blue doors: its side's brick at the back */
    { "b1_00014", rm_building,
      "src=east,span=18:-43,roof=0,over=0,rim=1,rimat=22,rimdrop=6,groundwalls=1,pipes=2.4:55:0.18:0.5" },
    /* brick warehouse, green doors: its side's brick at the back */
    { "b1_00015", rm_building,
      "src=east,span=18:-43,roof=0,over=0,rim=1,rimat=22,rimdrop=6,groundwalls=1,twin=38:40" },
    /* warehouse, glass roof: its sides' wall at the back, the roof's end, six copper tanks */
    { "b1_00040", rm_hall, "corner=8.4,tanks=0:6:0.8,pipe=2.2" },
    /* wooden house, red roof: its back in its sides' boards, the gable and the roof's end turned round */
    { "b1_00058", rm_tower,
      "corner=0,mirror=-40:40:40:70:0+-31:-26:16:35:0+26:31:16:35:0+23:31:3:46:0+-31:-23:3:46:0,"
      "wall=28:-23.7:23.7:-28:4:40.3" },
    /* caravan: a plain back, the front's own plain wall and trim carried round, the wheel turned round; no door
     * or windows */
    { "b1_00112", rm_tower,
      "mirror=-47:-9:33.9:45:0+9:32:33.9:45:0+-9:9:33.9:45:0+-23:-6:33.9:45:0+9:32:3:20.5:0:15:30,"
      "retex=-9:9:33.9:45:-10:-15.5:37:0:0.55,uclamp=8.9:31.1:33.9:45:-10:0.23:0.6+-23:-6.9:33.9:45:-10:0.23:0.4,"
      "panelz=21:20:27:-43:31:-22:20:34:-20:0.15:0.26+22:-15:12:-22:9:-22:4:20:-22:0.15:0.68" },
    /* Ferris wheel: cabins, hub and tower both ways, the back kiosk's back turned round, the front kiosk's back
     * into the passage */
    { "b1_00129", rm_tower,
      "mirror=-41:41:31:41:-31.1:-13:-11,panel=40:-30:15:-40:40:-50:4:31.2,two=-124:124:40.5:256,"
      "panelz=-12.2:0:15:-34:34:8.2:4:31.2+-12.2:-37:15:-40:-34:8.2:4:31.2+-12.2:37:15:34:40:8.2:4:31.2+"
      "-12.2:0:35:-34:34:8.2:31.2:40" },
    /* tree stump: its top's round picture is see-through along two of the top's edges */
    { "b1_00019", rm_tower, "picin=17.435:0.87,seal=0" },
    /* pergola with vines: each wooden frame and slat closed, the vines as they are (both sides) */
    { "b1_00105", rm_tower, "snap=-20:32:-58:-54,props=2.5:110:1" },
    /* light blue shop, roof terrace: its back wall in its sides, the parapet inside, the furniture closed */
    { "b1_00113", rm_tower,
      "corner=6,clipz=-32,wall=32:-32:32:-32:5:56,mirror=-32:32:49:57:-1:20:30,props=50.5:40" },
    /* grey-green building, roof pool: plain back in its sides, the parapet inside, railing and parasol both
     * sides, balcony pots closed */
    { "b1_00114", rm_tower,
      "corner=6,clipz=-36:-48:48,wall=48:-48:48:-36:4:96,mirror=-40:40:84:97:-2:20:30,rimwalls=84:-20:26:-22:12,"
      "two=46:61.5:54:71+-43:-19:107:120,props=54:30" },
    /* beige two-block building: its back in its sides, block by block */
    { "b1_00119", rm_tower,
      "corner=4,wall=36:-36:36:-42:3:44.6+-36:-36:2.3:-42:44.6:50.5+36:2.3:36:-42:44.6:59+38:2.3:38:-42:59:65.5,"
      "under=59.9,reside=36:-36:3:50.5" },
    /* white round-ended building: round wing closed by mirror and half turn, back walls in its sides,
     * inside-only walls both ways */
    { "b1_00120", rm_tower,
      "corner=4,halfturn=-36.8:6:70:90:135,"
      "mirror=-120:-16:0:70:6+-24:105:104:114:12.1:30:60+62:137:62:72:17.3:60:82,twoback=-20,"
      "clipz=-32.8:-16.1:-15.9,two=-112:-16:20:63.5+-24:105:105:114+62:129:57:72,"
      "wall=136:16.2:136:-46.4:2:71.4+-16:-16:96.4:-32.8:71.4:105.4+16.2:16.2:24.2:-46.8:71.4:92+"
      "63:63:68.3:-43.4:71.4:88.6" },
    /* pale green building, roof deck chair: plain back in its sides, the parapet inside, the chair closed */
    { "b1_00126", rm_tower, "corner=6,wall=24:-24:24:-24:4:48,mirror=-24:24:41:49:0:15:22,props=42.5:40" },
    /* two glass office blocks: each part's back in its sides' window grid */
    { "b1_00144", rm_tower,
      "corner=0,wall=-80:-80:0:-48:8:64+-72:-72:-8:-40:64:96+80:8:80:-40:8:48+72:16:72:-32:48:96,"
      "mirror=-78:-2:10:62:0+-70:-10:68:94:0+10:78:16:46:0+18:70:48:94:0" },
    /* vending machine: a plain back panel in its sides' metal */
    { "b1_00155", rm_tower, "corner=2,wall=12:-12:12:-8:3:40" },
    /* station hall, glass vault: the arch and the wings turned round, a plain back below the arch (no doors) */
    { "b1_00157", rm_tower,
      "corner=4,"
      "mirror=-56:72:59.9:84.5:-0.25:46:53+-56:-44:3:61:-2.75:50:53+60:72:3:61:-2.75:50:53+-79:-55:3:46:-2:40:50+"
      "71:95:3:46:-2:40:50,"
      "wall=72:-44:60:-48.6:4:60" },
    /* orange and blue round-cornered building: back panels per storey, the band capped, porch and plinth closed */
    { "b1_00160", rm_tower,
      "corner=4,"
      "panel=-30:-10:85:-42.1:56.4:-22:10:49+-30:-10:85:-42.1:56.4:-22:49:74+-30:-10:85:-30:56.3:-22:74:96+"
      "-30:-10:85:-42.1:-30:-22:74:85+63.3:0:7:-63.4:63.4:-23:4:10+63.9:-10:60:-41.4:-30:21.2:49:70.9,"
      "panelx=63.9:-10:60:-41.4:21.2:27.2:49:70.9:-1+-30:15:30:-38.3:21.2:27.3:4:34:-1+"
      "-30:15:30:38.3:21.2:27.3:4:34:1+-30:15:30:-30.8:21.2:27.3:34:46.1:-1+-30:15:30:30.8:21.2:27.3:34:46.1:1,"
      "two=-47:-37:84.9:106+59:64.5:70.7:74.1,wall=64.4:-34.2:64.4:-25.1:96:100,"
      "mirror=-46:64.5:48.9:74.1:-0.4:15:28+-39:-8.9:3.9:34.1:33.65:39:41+8.9:39:3.9:34.1:33.65:39:41+"
      "-9.1:9.1:33.9:46.2:33.65:39:41" },
    /* cream building, green hipped roof: its back slope turned round, a back wall in its sides' corrugation */
    { "b1_00246", rm_tower,
      "panelz=24:-40:20:-52:52:-24:9:35+24:-40:6:-52:52:-24:4:9+24:-40:36.5:-52:52:-24:35:38,"
      "mirror=-59:59:37.9:63.1:0:0:25.5+-59:59:37.9:63.1:0:26.5:31+-49:-42:2:60:0:24.5:27.5+42:49:2:60:0:24.5:27.5" },
    /* control tower: its north faces, back walls and undersides */
    { "b1_00057", rm_tower,
      "corner=6,mirror=-30:30:84:120.5:20+-52:-43:58:72:20,"
      "wall=52.8:-52.9:52.8:-34.7:4:44+59.2:-52.5:52.5:-40:44:56+20:-20:20:-4:50.2:84,under=44+84" },
    /* candle chandelier: a round frame, round candles, flames from any side */
    { "b0_00119", rm_chandelier, "candle=3,flame=2,glow=1" },
    { "b0_00061", rm_floor, "" },                   /* boxes (Cold Storage) */
    { "b0_00111", rm_floor, "" },                   /* floor glow (Chargestone Cave) */
    { "b0_00112", rm_floor, "" },                   /* floor glow (Chargestone Cave) */
};

/*
 * Things the maps draw into their own mesh with a picture of their own, the
 * same thing in many chunks: remade by the picture's name, wherever a chunk's
 * mesh uses it, on that picture's triangles.  (A table row of the chunk
 * itself, above, runs first.)
 */
static const BmapRemade k_pictures[] = {
    { "plant01", rm_bush, "" },     /* the towns' flower hedge: leaves on a closed core */
    { "nagaisu", rm_bench, "" },    /* the wooden bench of towns and routes: the faces the map left out, its legs posts */
};

const BmapRemade *bmap_remade_at(unsigned i)
{
    return i < sizeof k_remade / sizeof k_remade[0] ? &k_remade[i] : NULL;
}

const BmapRemade *bmap_remade_picture_at(unsigned i)
{
    return i < sizeof k_pictures / sizeof k_pictures[0] ? &k_pictures[i] : NULL;
}

const BmapRemade *bmap_remade_find(const char *name)
{
    size_t i;

    for (i = 0; i < sizeof k_remade / sizeof k_remade[0]; i++) {
        if (strcmp(k_remade[i].name, name) == 0) {
            return &k_remade[i];
        }
    }
    return NULL;
}
