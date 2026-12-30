/* Kyurem's cave, the rock over the flying dragon: its lit side ends just past the DS picture.  It goes on the way the
 * other side does, down and into the dark.  White 2's rock is seen from its other side. */
static const Corner k_ceiling_corner[] = {
    { -2108, 1973, 8413, 2508, 1531, 0 }, { -3548, 805, 8369, 2214, 1531, 0 }, { -3971, -362, 8349, 1846, 1531, 0 },
    { -2955, 2882, 3063, 2503, 509, 0x294A }, { -4723, 1387, 3000, 2210, 509, 0x18C6 }, { -5408, -254, 2960, 1841, 509, 0 },
    { -3319, 3271, 771, 2501, 71, 0x4E73 }, { -5226, 1637, 700, 2208, 71, 0x18C6 }, { -6024, -208, 650, 1840, 71, 0 },
    { -3722, 3704, -1777, 2499, -436, 0x2529 }, { -5786, 1914, -1870, 2206, -436, 0x0C63 }, { -6708, -157, -1920, 1838, -436, 0 },
    { -4126, 4137, -4324, 2497, -942, 0 }, { -6345, 2191, -4430, 2204, -942, 0 }, { -7392, -105, -4490, 1837, -942, 0 },
};
static const Part k_ceiling = { 3, 5, 0, 0, k_ceiling_corner };
static const Part k_ceiling_turned = { 3, 5, 1, 0, k_ceiling_corner };

/* The pier of scene 4: the sea, two sheets of water one over the other, to the left and behind. */
static const Corner k_port_sea_left_corner[] = {
    { -8192, -640, -6397, -6397, -11481, 0 }, { -32000, -640, -6397, -6397, 12327, 0 },
    { -8192, -640, -4096, -4096, -11264, 0 }, { -32000, -640, -4096, -4096, 12544, 0 },
    { -8192, -640, 1024, 0, -11264, 0 }, { -32000, -640, 1024, 0, 12544, 0 },
    { -8192, -640, 1024, -8192, -11650, 0 }, { -32000, -640, 1024, -8192, 12158, 0 },
    { -8192, -640, 6144, -4096, -11264, 0 }, { -32000, -640, 6144, -4096, 12544, 0 },
    { -8192, -640, 10240, 0, -11264, 0 }, { -32000, -640, 10240, 0, 12544, 0 },
};
static const Part k_port_sea_left = { 2, 6, 0, 0x7FC00, k_port_sea_left_corner };

static const Corner k_port_sea_back_corner[] = {
    { 5131, -640, -32000, -16640, -12461, 0 }, { 4096, -640, -32000, -16640, -11481, 0 }, { 4096, -640, -32000, -16640, -15360, 0 }, { 0, -640, -32000, -16640, -11481, 0 }, { 0, -640, -32000, -16640, -15360, 0 }, { -4096, -640, -32000, -16640, -11481, 0 }, { -4096, -640, -32000, -16640, -15360, 0 }, { -8191, -640, -32000, -16640, -11481, 0 }, { -32000, -640, -32000, -16640, 12328, 0 },
    { 5131, -640, -6397, 8963, -12461, 0 }, { 4096, -640, -6397, 8963, -11481, 0 }, { 4096, -640, -6397, 8963, -15360, 0 }, { 0, -640, -6397, 8963, -11481, 0 }, { 0, -640, -6397, 8963, -15360, 0 }, { -4096, -640, -6397, 8963, -11481, 0 }, { -4096, -640, -6397, 8963, -15360, 0 }, { -8191, -640, -6397, 8963, -11481, 0 }, { -32000, -640, -6397, 8963, 12328, 0 },
};
static const Part k_port_sea_back = { 9, 2, 0, 0x7FC00, k_port_sea_back_corner };

static const Corner k_port_glint_left_corner[] = {
    { -8192, -432, -6397, -1963, 13698, 0 }, { -32000, -432, -6397, -1963, -7866, 0 },
    { -8192, -432, -4094, -4482, 13698, 0 }, { -32000, -432, -4094, -4482, -7866, 0 },
    { -8192, -432, 1024, -8192, 13698, 0 }, { -32000, -432, 1024, -8192, -7866, 0 },
    { -8192, -432, 1024, 0, 13698, 0 }, { -32000, -432, 1024, 0, -7866, 0 },
    { -8192, -432, 6146, -4482, 13698, 0 }, { -32000, -432, 6146, -4482, -7866, 0 },
    { -8192, -432, 10240, -8192, 13698, 0 }, { -32000, -432, 10240, -8192, -7866, 0 },
};
static const Part k_port_glint_left = { 2, 6, 0, 0x7FC00, k_port_glint_left_corner };

static const Corner k_port_glint_back_corner[] = {
    { 5131, -432, -32000, 10697, 14634, 0 }, { 4098, -432, -32000, 10697, 13698, 0 }, { 4097, -432, -32000, 10697, 17408, 0 }, { 1, -432, -32000, 10697, 13698, 0 }, { 1, -432, -32000, 10697, 17408, 0 }, { -4095, -432, -32000, 10697, 13698, 0 }, { -4095, -432, -32000, 10697, 17408, 0 }, { -8191, -432, -32000, 10697, 13698, 0 }, { -32000, -432, -32000, 10697, -7867, 0 },
    { 5131, -432, -6397, -17323, 14634, 0 }, { 4098, -432, -6397, -17323, 13698, 0 }, { 4097, -432, -6397, -17323, 17408, 0 }, { 1, -432, -6397, -17323, 13698, 0 }, { 1, -432, -6397, -17323, 17408, 0 }, { -4095, -432, -6397, -17323, 13698, 0 }, { -4095, -432, -6397, -17323, 17408, 0 }, { -8191, -432, -6397, -17323, 13698, 0 }, { -32000, -432, -6397, -17323, -7867, 0 },
};
static const Part k_port_glint_back = { 9, 2, 0, 0x7FC00, k_port_glint_back_corner };

/* the port: the sea on the right, behind the quay and beyond */
static const Corner k_port_sea_right_corner[] = {
    { 29000, -640, -32000, -16640, -19946, 0 }, { 5131, -640, -32000, -16640, 3923, 0 },
    { 29000, -640, -6397, 8963, -19946, 0 }, { 5131, -640, -6397, 8963, 3923, 0 },
    { 29000, -640, -6397, -6397, -20970, 0 }, { 5131, -640, -6397, -6397, 2899, 0 },
    { 29000, -640, -4096, -4096, -20808, 0 }, { 5131, -640, -4096, -4096, 3061, 0 },
    { 29000, -640, 1024, 0, -20808, 0 }, { 5131, -640, 1024, 0, 3061, 0 },
    { 29000, -640, 1024, -8192, -21095, 0 }, { 5131, -640, 1024, -8192, 2774, 0 },
    { 29000, -640, 6144, -4096, -20808, 0 }, { 5131, -640, 6144, -4096, 3061, 0 },
    { 29000, -640, 10240, 0, -20808, 0 }, { 5131, -640, 10240, 0, 3061, 0 },
};
static const Part k_port_sea_right = { 2, 8, 0, 0x7FC00, k_port_sea_right_corner };
static const Corner k_port_glint_right_corner[] = {
    { 29000, -432, -32000, 10697, 19851, 0 }, { 5131, -432, -32000, 10697, -1750, 0 },
    { 29000, -432, -6397, -17323, 19851, 0 }, { 5131, -432, -6397, -17323, -1750, 0 },
    { 29000, -432, -6397, -1963, 27019, 0 }, { 5131, -432, -6397, -1963, 5418, 0 },
    { 29000, -432, -4094, -4482, 27019, 0 }, { 5131, -432, -4094, -4482, 5418, 0 },
    { 29000, -432, 1024, -8192, 27019, 0 }, { 5131, -432, 1024, -8192, 5418, 0 },
    { 29000, -432, 1024, 0, 27019, 0 }, { 5131, -432, 1024, 0, 5418, 0 },
    { 29000, -432, 6146, -4482, 27019, 0 }, { 5131, -432, 6146, -4482, 5418, 0 },
    { 29000, -432, 10240, -8192, 27019, 0 }, { 5131, -432, 10240, -8192, 5418, 0 },
};
static const Part k_port_glint_right = { 2, 8, 0, 0x7FC00, k_port_glint_right_corner };

/* The airfield: the grass on both sides of the runway, a little under it. */
static const Corner k_field_left_corner[] = {
    { -1725, -34, -5400, -2815, -8694, 0 }, { -16000, -34, -5400, -24125, -8694, 0 },
    { -1725, -34, 13435, -2815, 20737, 0 }, { -16000, -34, 13435, -24125, 20737, 0 },
};
static const Part k_field_left = { 2, 2, 0, 0x7FC00, k_field_left_corner };

static const Corner k_field_right_corner[] = {
    { 16000, -34, -10930, 23645, -17335, 0 }, { 1705, -34, -10930, 2305, -17335, 0 },
    { 16000, -34, 13435, 23645, 20737, 0 }, { 1705, -34, 13435, 2305, 20737, 0 },
};
static const Part k_field_right = { 2, 2, 0, 0x7FC00, k_field_right_corner };

/* The big cruiser's quay, scene 2: the sea's two sheets go on to the left and behind the quay. */
static const Corner k_quay_sea_corner[] = {
    { 512, -896, -32000, 256, -15488, 0 }, { -3584, -896, -32000, -1792, -15488, 0 }, { -32000, -896, -32000, -16000, -15488, 0 },
    { 512, -896, -8704, 256, -3840, 0 }, { -3584, -896, -8704, -1792, -3840, 0 }, { -32000, -896, -8704, -16000, -3840, 0 },
};
static const Part k_quay_sea = { 3, 2, 0, 0x7FC00, k_quay_sea_corner };

static const Corner k_quay_sea_left_corner[] = {
    { -3584, -896, -8704, -1792, -3840, 0 }, { -32000, -896, -8704, -16000, -3840, 0 },
    { -3584, -896, 12544, -1792, 6784, 0 }, { -32000, -896, 12544, -16000, 6784, 0 },
};
static const Part k_quay_sea_left = { 2, 2, 0, 0x7FC00, k_quay_sea_left_corner };

static const Corner k_quay_glint_corner[] = {
    { 512, -688, -32000, 256, 9729, 0 }, { -3583, -688, -32000, 2304, 9729, 0 }, { -32000, -688, -32000, 16512, 9729, 0 },
    { 512, -688, -8704, 256, -1919, 0 }, { -3583, -688, -8704, 2304, -1919, 0 }, { -32000, -688, -8704, 16512, -1919, 0 },
};
static const Part k_quay_glint = { 3, 2, 0, 0x7FC00, k_quay_glint_corner };

static const Corner k_quay_glint_left_corner[] = {
    { -3583, -688, -8704, 2304, -1919, 0 }, { -32000, -688, -8704, 16512, -1919, 0 },
    { -3583, -688, 12546, 2304, -12544, 0 }, { -32000, -688, 12546, 16512, -12544, 0 },
};
static const Part k_quay_glint_left = { 2, 2, 0, 0x7FC00, k_quay_glint_left_corner };

/* The harbour of scene 10: the street goes on to the right. */
static const Corner k_harbour_road_corner[] = {
    { 24000, 320, -20000, 12000, -9488, 0 }, { 8199, 320, -20000, 4100, -9488, 0 },
    { 24000, 320, -6138, 12000, -2557, 0 }, { 8199, 320, -6138, 4100, -2557, 0 },
    { 24000, 320, 2360, 12000, 1692, 0 }, { 8199, 320, 2360, 4100, 1692, 0 },
};
static const Part k_harbour_road = { 2, 3, 0, 0x7FC00, k_harbour_road_corner };

/* The Ferris wheel's park, scene 3: the water goes on to the left. */
static const Corner k_park_water_corner[] = {
    { -7700, -819, -20000, -2496, -7301, 0 }, { -30000, -819, -20000, -11207, -7301, 0 },
    { -7700, -819, 20000, -2496, 8324, 0 }, { -30000, -819, 20000, -11207, 8324, 0 },
};
static const Part k_park_water = { 2, 2, 0, 0x7FC00, k_park_water_corner };

/* The city under the frigate, scenes 14 and 15: its paving under all of it, further than the streets go. */
static const Corner k_city_ground_corner[] = {
    { 30000, -2200, -30000, 18750, -18750, 0 }, { -30000, -2200, -30000, -18750, -18750, 0 },
    { 30000, -2200, 30000, 18750, 18750, 0 }, { -30000, -2200, 30000, -18750, 18750, 0 },
};
static const Part k_city_ground = { 2, 2, 0, 0x7FC00, k_city_ground_corner };

/* The light under the gaps of that paving. */
static const Corner k_city_light_corner[] = {
    { 30000, -2700, -30000, 18750, -18750, 0 }, { -30000, -2700, -30000, -18750, -18750, 0 },
    { 30000, -2700, 30000, 18750, 18750, 0 }, { -30000, -2700, 30000, -18750, 18750, 0 },
};
static const Part k_city_light = { 2, 2, 0, 0x7FC00, k_city_light_corner };

static const Corner k_old_city_ground_corner[] = {
    { 30000, -1950, -30000, 18750, -18750, 0 }, { -30000, -1950, -30000, -18750, -18750, 0 },
    { 30000, -1950, 30000, 18750, 18750, 0 }, { -30000, -1950, 30000, -18750, 18750, 0 },
};
static const Part k_old_city_ground = { 2, 2, 0, 0x7FC00, k_old_city_ground_corner };

/* The city behind the ship, scene 23: the skyline's low end goes on to both sides. */
static const Corner k_skyline_right_corner[] = {
    { 11403, 6400, 0, 4262, 0, 0 }, { 11403, -5221, 0, 4262, 2015, 0 },
    { 23000, 6400, 0, 5206, 0, 0 }, { 23000, -5221, 0, 5206, 2015, 0 },
};
static const Part k_skyline_right = { 2, 2, 0, 0x1FF00000, k_skyline_right_corner };

static const Corner k_skyline_left_corner[] = {
    { -23000, 6400, 0, 5206, 0, 0 }, { -23000, -5221, 0, 5206, 2015, 0 },
    { -11403, 6400, 0, 4262, 0, 0 }, { -11403, -5221, 0, 4262, 2015, 0 },
};
static const Part k_skyline_left = { 2, 2, 0, 0x1FF00000, k_skyline_left_corner };

/* The Plasma Frigate, the light that lies over the first picture: its upper and its lower edge, away from the
 * picture. */
static const Corner k_light_upper_corner[] = {
    { -1331, 792, 5214, 238, 10, 0x7FFF }, { 1205, 3204, -4214, 238, 10, 0x7FFF },
    { -1275, -1104, 4770, 238, 10, 0x7FFF }, { 1261, 1308, -4658, 238, 10, 0x7FFF },
};
static const Part k_light_upper = { 2, 2, 0, 0, k_light_upper_corner };
static const Corner k_light_lower_corner[] = {
    { -1261, -1578, 4658, 238, 1008, 0x7FFF }, { 1275, 834, -4770, 238, 1008, 0x7FFF },
    { -1177, -4422, 3992, 238, 1008, 0x7FFF }, { 1359, -2010, -5436, 238, 1008, 0x7FFF },
};
static const Part k_light_lower = { 2, 2, 0, 0, k_light_lower_corner };

/* The same scene from above at last: the band of cloud (low) and sky (high) behind the ship goes straight on. */
static const Corner k_band_right_low_corner[] = {
    { -6165, 7435, -7393, 128, 2, 0x7FFF }, { 13835, 7435, -7993, 128, 2, 0x7FFF },
    { -6055, 9297, -8160, 128, 2, 0x7FFF }, { 13945, 9297, -8760, 128, 2, 0x7FFF },
};
static const Part k_band_right_low = { 2, 2, 0, 0, k_band_right_low_corner };
static const Corner k_band_right_high_corner[] = {
    { -6055, 9297, -8160, 1016, 958, 0x7FFF }, { 13945, 9297, -8760, 2020, 958, 0x7FFF },
    { -5944, 19985, -8926, 1024, 16, 0x7FFF }, { 14056, 19985, -9526, 2028, 16, 0x7FFF },
};
static const Part k_band_right_high = { 2, 2, 0, 0, k_band_right_high_corner };
static const Corner k_band_left_low_corner[] = {
    { -28350, 5661, 6609, 36, 253, 0x7FFF }, { -18898, 5661, -4239, 36, 253, 0x7FFF },
    { -29718, 7435, 4219, 36, 2, 0x7FFF }, { -20266, 7435, -6629, 36, 2, 0x7FFF },
    { -29608, 9297, 3453, 36, 2, 0x7FFF }, { -20156, 9297, -7395, 36, 2, 0x7FFF },
};
static const Part k_band_left_low = { 2, 3, 0, 0, k_band_left_low_corner };
static const Corner k_band_left_high_corner[] = {
    { -29608, 9297, 3453, -680, 958, 0x7FFF }, { -20156, 9297, -7395, 0, 958, 0x7FFF },
    { -29498, 19985, 2686, -672, 16, 0x7FFF }, { -20046, 19985, -8162, 8, 16, 0x7FFF },
};
static const Part k_band_left_high = { 2, 2, 0, 0, k_band_left_high_corner };

/* The two dragons: beams that end where the DS picture does go straight on. */
static const Corner k_beam_hit_end_corner[] = {
    { 955, 123, 6921, -394, 1009, 0x7CBF }, { 930, 123, 6444, 0, 1009, 0x765E }, { 898, 123, 5967, 394, 1009, 0x7CBF },
    { 37, 9, 1797, -394, 1009, 0x7CBF }, { 192, 9, 1680, 0, 1009, 0x765E }, { 346, 9, 1563, 394, 1009, 0x7CBF },
};
static const Part k_beam_hit_end = { 3, 2, 0, 0, k_beam_hit_end_corner };
static const Corner k_beam_chase_end_corner[] = {
    { -1279, -724, 7966, -173, 1004, 0x7D3F }, { -1181, -671, 8141, 0, 1004, 0x7F1F }, { -1082, -625, 8310, 173, 1004, 0x7D3F },
    { -301, -202, 2008, -173, 1004, 0x7D3F }, { -215, -107, 2045, 0, 1004, 0x7F1F }, { -128, -13, 2082, 173, 1004, 0x7D3F },
};
static const Part k_beam_chase_end = { 3, 2, 0, 0, k_beam_chase_end_corner };

/* The Plasma Frigate at night: the ring of light is open at its left side, here it is closed. */
static const Corner k_night_light_corner[] = {
    { -900, 1784, 2769, 261, 9, 0x7FE0 }, { -1345, -1784, 4141, 261, 1014, 0x4548 },
    { -2356, 1784, 1711, 261, 9, 0x7FE0 }, { -3522, -1784, 2559, 261, 1014, 0x4548 },
    { -2912, 1784, 0, 261, 9, 0x7FE0 }, { -4354, -1784, 0, 261, 1014, 0x4548 },
    { -2356, 1784, -1711, 261, 9, 0x7FE0 }, { -3522, -1784, -2559, 261, 1014, 0x4548 },
    { -900, 1784, -2769, 261, 9, 0x7FE0 }, { -1345, -1784, -4141, 261, 1014, 0x4548 },
    { 900, 1784, -2769, 261, 9, 0x7FE0 }, { 1345, -1784, -4141, 261, 1014, 0x4548 },
};
static const Part k_night_light = { 2, 6, 0, 0, k_night_light_corner };
static const Corner k_beam_chase_end_2_corner[] = {
    { -4887, -3234, 9945, -173, 1024, 0x5956 }, { -4819, -3187, 10093, 0, 1024, 0x5956 }, { -4758, -3146, 10240, 173, 1024, 0x5956 },
    { -1239, -792, 3993, -173, 1024, 0x5956 }, { -1141, -727, 4057, 0, 1024, 0x5956 }, { -1044, -662, 4120, 173, 1024, 0x5956 },
};
static const Part k_beam_chase_end_2 = { 3, 2, 0, 0, k_beam_chase_end_2_corner };
static const Corner k_beam_chase_end_3_corner[] = {
    { -4414, -4949, 9831, -173, 1024, 0x5956 }, { -4392, -4871, 9978, 0, 1024, 0x5956 }, { -4377, -4793, 10126, 173, 1024, 0x5956 },
    { -982, -1643, 3939, -173, 1024, 0x5956 }, { -936, -1535, 4002, 0, 1024, 0x5956 }, { -891, -1427, 4066, 173, 1024, 0x5956 },
};
static const Part k_beam_chase_end_3 = { 3, 2, 0, 0, k_beam_chase_end_3_corner };
static const Corner k_beam_chase_end_4_corner[] = {
    { -2045, -3540, 8705, -173, 1014, 0x5956 }, { -1911, -3511, 8952, 0, 1014, 0x5956 }, { -1783, -3475, 9212, 173, 1014, 0x5956 },
    { -443, -960, 2963, -173, 1014, 0x5956 }, { -393, -847, 3012, 0, 1014, 0x5956 }, { -343, -733, 3062, 173, 1014, 0x5956 },
};
static const Part k_beam_chase_end_4 = { 3, 2, 0, 0, k_beam_chase_end_4_corner };

/* The dragon over the sea, scenes 6 and 7: the water ends a line above the picture's lower edge. */
static const Corner k_open_sea_corner[] = {
    { -21400, -6149, -23686, -8514, 2335, 0x6A8E }, { -21400, -6199, -22676, -8514, 3139, 0x6A8E },
    { 21400, -6149, -23686, 31189, 2335, 0x6A8E }, { 21400, -6199, -22676, 31189, 3139, 0x6A8E },
};
static const Part k_open_sea = { 2, 2, 0, 0, k_open_sea_corner };

/* The quay of the big cruiser: its sky, clouds and hills beyond both ends. */
static const Corner k_quay_sky_corner[] = {
    { 29979, 1039, 16756, 256, 0, 0 }, { 21349, 1048, 3144, 256, 5, 0 },
    { 29873, -611, 16870, 256, 250, 0 }, { 21244, -611, 3258, 256, 250, 0 },
};
static const Part k_quay_sky = { 2, 2, 0, 0x7FC00, k_quay_sky_corner };
static const Corner k_quay_sky_left_corner[] = {
    { 731, 1076, -22355, 256, 5, 0 }, { -8260, 1090, -31270, 256, 0, 0 },
    { 627, -697, -22240, 256, 250, 0 }, { -8364, -697, -31154, 256, 250, 0 },
};
static const Part k_quay_sky_left = { 2, 2, 0, 0x7FC00, k_quay_sky_left_corner };
static const Corner k_quay_clouds_corner[] = {
    { 31428, 8595, 16682, 6144, 0, 0 }, { 22553, 8605, 2717, 4096, 0, 0 },
    { 31021, -649, 17112, 6144, 1024, 0 }, { 22156, -637, 3176, 4096, 1019, 0 },
};
static const Part k_quay_clouds = { 2, 2, 0, 0x7FC00, k_quay_clouds_corner };
static const Corner k_quay_clouds_left_corner[] = {
    { 1478, 8652, -23604, 0, 0, 0 }, { -7062, 8678, -32253, -1440, 0, 0 },
    { 1081, -590, -23145, 0, 1019, 0 }, { -7466, -566, -31814, -1440, 1024, 0 },
};
static const Part k_quay_clouds_left = { 2, 2, 0, 0x7FC00, k_quay_clouds_left_corner };
static const Corner k_quay_hills_corner[] = {
    { 30235, 1048, 16500, 8192, 0, 0 }, { 21605, 1048, 2888, 2048, 0, 0 },
    { 30235, -488, 16500, 8192, 512, 0 }, { 21605, -488, 2888, 2048, 512, 0 },
};
static const Part k_quay_hills = { 2, 2, 0, 0x1260025D, k_quay_hills_corner };
static const Corner k_quay_hills_left_corner[] = {
    { 987, 1076, -22611, -4096, 0, 0 }, { -8004, 1076, -31526, -8704, 0, 0 },
    { 987, -460, -22611, -4096, 512, 0 }, { -8004, -460, -31526, -8704, 512, 0 },
};
static const Part k_quay_hills_left = { 2, 2, 0, 0x16C00298, k_quay_hills_left_corner };

/* The plane in the air: the table mountain has its other side, the low mist goes on. */
static const Corner k_mesa_side_corner[] = {
    { 4977, 0, 3301, 4340, 119, 0 }, { 5468, 0, 3280, 4464, 131, 0 }, { 6577, 0, 2550, 4744, 206, 0 }, { 7414, 0, 1403, 4955, 354, 0 }, { 8599, 0, 1202, 5254, 374, 0 }, { 9531, 0, 389, 5490, 471, 0 }, { 11115, 0, 110, 5890, 504, 0 }, { 11660, 0, -1344, 6027, 679, 0 }, { 12519, 0, -4090, 6244, 1008, 0 },
    { 4977, 0, -4096, 4340, 1010, 0 }, { 5468, 0, -4096, 4464, 1010, 0 }, { 6577, 0, -4096, 4744, 1010, 0 }, { 7414, 0, -4096, 4955, 1010, 0 }, { 8599, 0, -4096, 5254, 1010, 0 }, { 9531, 0, -4096, 5490, 1010, 0 }, { 11115, 0, -4096, 5890, 1010, 0 }, { 11660, 0, -4096, 6027, 1010, 0 }, { 12519, 0, -4096, 6244, 1010, 0 },
};
static const Part k_mesa_side = { 9, 2, 0, 0x1FF00000, k_mesa_side_corner };
/* the big mountain goes on at the picture's right side, its left side ends as it did */
static const Corner k_mountain_side_corner[] = {
    { -13169, 0, 4096, -921, 0, 0 }, { -4096, 0, 4096, 1596, 0, 0 },
    { -13169, 0, -4096, -921, 1028, 0 }, { -4096, 0, -4096, 1596, 1028, 0 },
};
static const Part k_mountain_side = { 2, 2, 0, 0x1FF00000, k_mountain_side_corner };
static const Corner k_mist_side_corner[] = {
    { 572, 0, 4096, 65, 0, 0 }, { 12000, 0, 4096, 65, 0, 0 },
    { 572, 0, -4096, 65, 256, 0 }, { 12000, 0, -4096, 65, 256, 0 },
};
static const Part k_mist_side = { 2, 2, 0, 0x7FC00, k_mist_side_corner };
static const Corner k_mist_mesa_corner[] = {
    { -12000, 0, 3230, 106, 79, 0 }, { -1674, 0, 3230, 106, 79, 0 },
    { -12000, 0, -4096, 106, 241, 0 }, { -1674, 0, -4096, 106, 241, 0 },
};
static const Part k_mist_mesa = { 2, 2, 0, 0x1FF00000, k_mist_mesa_corner };
static const Corner k_mist_mesa_2_corner[] = {
    { -12000, 0, 4144, 106, -13, 0 }, { -1674, 0, 4144, 106, -13, 0 },
    { -12000, 0, -4096, 106, 267, 0 }, { -1674, 0, -4096, 106, 267, 0 },
};
static const Part k_mist_mesa_2 = { 2, 2, 0, 0x1FF00000, k_mist_mesa_2_corner };
/* and at the other end */
static const Corner k_mist_mesa_right_corner[] = {
    { 1668, 0, 3230, 45, 79, 0 }, { 12000, 0, 3230, 45, 79, 0 },
    { 1668, 0, -4096, 45, 241, 0 }, { 12000, 0, -4096, 45, 241, 0 },
};
static const Part k_mist_mesa_right = { 2, 2, 0, 0x1FF00000, k_mist_mesa_right_corner };
static const Corner k_mist_mesa_right_2_corner[] = {
    { 1668, 0, 4144, 45, -13, 0 }, { 12000, 0, 4144, 45, -13, 0 },
    { 1668, 0, -4096, 45, 267, 0 }, { 12000, 0, -4096, 45, 267, 0 },
};
static const Part k_mist_mesa_right_2 = { 2, 2, 0, 0x1FF00000, k_mist_mesa_right_2_corner };
