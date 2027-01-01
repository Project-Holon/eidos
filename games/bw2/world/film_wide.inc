    /* a dragon flies off over the sea, no script starts these two: the sea's three strips, the haze over it, the sky */
    { 6, 186, { WIDE_MORE(17, 4, k_open_sea), WIDE(18, 4, 1), WIDE(19, 4, 1), WIDE(20, 4, 1), WIDE(21, 4, 1),
                /* the haze, a card for each screen: one card for the whole picture */
                HAZE(4, 4, 4), NONE(7) } },
    { 7, 199, { WIDE_MORE(14, 4, k_open_sea), WIDE(15, 4, 1), WIDE(16, 4, 1), WIDE(17, 4, 1), WIDE(18, 4, 1), HAZE(0, 4, 4), NONE(3) } },
    /* the Plasma Frigate rises (by day, in the evening, at night): the light over the sea, the sea from above and its
     * glitter, the flat clouds under the ship (without the last dots of their picture along their two long sides: it
     * begins again there, as a thin line) */
#define HEM 0.98f
    { 13, 416, { LONG_MORE(3, 4, k_light_upper, k_light_lower), WIDE(20, 3, 3), GRID(24, 8, 8), GRID(25, 5, 5), WIDE(26, 3, 3), MORE_2(34, k_sheet_front_left, k_sheet_front_right), MORE_3(35, k_sheet_back_left, k_sheet_back_right, k_ring), 
                 WIDE(36, 4, HEM), MORE_2(37, k_band_left_low, k_band_right_low),
                 MORE_2(38, k_band_left_high, k_band_right_high),
                 WIDE(39, 4, HEM), WIDE(40, 4, HEM), WIDE(41, 4, HEM), WIDE(42, 4, HEM), WIDE(43, 4, HEM), WIDE(44, 4, 1) } },
#define LATE WIDE(19, 3, 3), WIDE(23, 3, 3), GRID(24, 8, 8), GRID(25, 5, 5), MORE_2(33, k_sheet_front_left, k_sheet_front_right), MORE_3(34, k_sheet_back_left, k_sheet_back_right, k_ring), WIDE(35, 4, HEM), \
             MORE_2(36, k_band_left_low, k_band_right_low), \
             MORE_2(37, k_band_left_high, k_band_right_high), \
             WIDE(38, 4, HEM), WIDE(39, 4, HEM), WIDE(40, 4, HEM), WIDE(41, 4, HEM), WIDE(42, 4, HEM), WIDE(43, 4, 1)
    { 13, 425, { LONG_MORE(3, 4, k_dusk_upper, k_dusk_lower), LATE } },
    { 13, 434, { ONLY(3, k_night_light), LATE } },
#undef LATE
#undef HEM
    /* Kyurem's cave (Black 2's scene, White 2's): the ceiling over the flying dragon, the beams, the light under them */
    { 17, 24, { MORE(0, k_ceiling) } },
    { 17, 162, { FAR_END(30, 5), MORE(0, k_beam_hit_end), MORE(7, k_beam_chase_end),
                 MORE(3, k_beam_chase_end_2), MORE(4, k_beam_chase_end_3), MORE(24, k_beam_chase_end_4),
                 ENDS(8, 0, 12), ENDS(9, 0, 12), ENDS(10, 12, 0), ENDS(11, 0, 12), ENDS(12, 12, 0), ENDS(13, 12, 0), ENDS(14, 0, 12),
                 ENDS(26, 0, 5), ENDS(27, 0, 5), ENDS(28, 0, 5), ENDS(29, 0, 5) } },
    { 17, 132, { WIDE(0, 8, 1), LONG(3, 3) } },
    { 20, 29, { MORE(9, k_ceiling_turned) } },
    { 20, 174, { FAR_END(28, 5), MORE(0, k_beam_hit_end), MORE(7, k_beam_chase_end),
                 MORE(3, k_beam_chase_end_2), MORE(4, k_beam_chase_end_3), MORE(24, k_beam_chase_end_4),
                 ENDS(8, 0, 12), ENDS(9, 0, 12), ENDS(10, 12, 0), ENDS(11, 0, 12), ENDS(12, 12, 0), ENDS(13, 12, 0), ENDS(14, 0, 12),
                 ENDS(31, 0, 5), ENDS(32, 0, 5), ENDS(33, 0, 5), ENDS(34, 0, 5) } },
    { 20, 147, { WIDE(0, 8, 1), LONG(3, 3) } },
    /* Kyurem lands (the smoke at both sides), and draws the other dragon in: the pale card before the camera, the dust at its feet */
    { 16, 128, { MIRROR(41, -2), MIRROR(42, -2) } },
    { 18, 137, { WIDE(21, 8, 1), MIRROR(28, 5), MIRROR(29, 5) } },
    /* the lightning out of the light goes on to the picture's edge; the light itself lies over the one on the floor behind it */
    { 18, 166, { BOLTS(0, 1, 0), BOLTS(1, 1, 0), FIRM(4) } },
    { 19, 169, { BOLTS(0, 1, 0), BOLTS(1, 1, 0), BOLTS(2, 1, 0), FIRM(5), UNDER(4, 8) } },
    { 21, 178, { FIRM(5) } },
    { 22, 178, { FIRM(5) } },
    { 21, 152, { WIDE(21, 8, 1), MIRROR(28, 5), MIRROR(29, 5) } },
    /* the changed Kyurem: the dark card over the floor before it steps out, the smoke at its feet */
    { 19, 142, { WIDE(0, 8, 1), WIDE(1, 4, 1), GRID(14, 4, 1) } },
    { 22, 157, { WIDE(8, 8, 1), WIDE(9, 4, 1), GRID(20, 4, 1) } },
    /* a ship at the pier: the sea's two sheets of water */
    { 4, 256, { MORE_3(14, k_port_sea_left, k_port_sea_back, k_port_sea_right), MORE_3(15, k_port_glint_left, k_port_glint_back, k_port_glint_right) } },
    /* the big cruiser at its quay, the harbour's street */
    { 2, 39, { MORE_2(9, k_quay_sea, k_quay_sea_left), MORE_2(10, k_quay_glint, k_quay_glint_left),
                MORE_2(12, k_quay_sky, k_quay_sky_left), MORE_2(13, k_quay_clouds, k_quay_clouds_left),
                MORE_2(14, k_quay_hills, k_quay_hills_left) } },
    { 10, 462, { WIDE(1, 3, 3), WIDE(2, 3, 3), MORE(12, k_harbour_road) } },
    /* the Ferris wheel (four seasons): the water */
    { 3, 208, { MORE(1, k_park_water) } },
    { 3, 211, { MORE(1, k_park_water) } },
    { 3, 214, { MORE(1, k_park_water) } },
    { 3, 217, { MORE(1, k_park_water) } },
    /* the frigate over Opelucid City (Black 2's city, White 2's, four seasons): the ground */
    { 14, 86, { MORE(20, k_city_ground), MORE(24, k_city_light) } },
    { 14, 91, { MORE(20, k_city_ground), MORE(24, k_city_light) } },
    { 14, 97, { MORE(20, k_city_ground), MORE(24, k_city_light) } },
    { 14, 102, { MORE(20, k_city_ground), MORE(24, k_city_light) } },
    { 15, 108, { MORE(28, k_old_city_ground) } },
    { 15, 113, { MORE(28, k_old_city_ground) } },
    { 15, 118, { MORE(28, k_old_city_ground) } },
    { 15, 123, { MORE(28, k_old_city_ground) } },
    /* the ship before the city (by day, in the evening, at night): the light in the sky and the skyline */
    { 23, 390, { LONG(2, 4), MORE_2(3, k_skyline_right, k_skyline_left) } },
    { 23, 394, { LONG(3, 4), MORE_2(4, k_skyline_right, k_skyline_left) } },
    { 23, 398, { LONG(3, 4), MORE_2(4, k_skyline_right, k_skyline_left) } },
    /* a plane on the airfield (four seasons): the grass, then in the air the fence, the trees, the mountains and the mist */
#define AIR WIDE(0, 3, 1), CARDS(3, 2), WIDE(4, 2, 1), WIDE(5, 2, 1), MORE(10, k_mist_side), MORE(13, k_mountain_side), WIDE(14, 2, 1), WIDE(15, 2, 1)
    { 24, 346, { MORE_2(22, k_field_left, k_field_right), AIR } },
    { 24, 350, { MORE_2(22, k_field_left, k_field_right), AIR } },
    { 24, 354, { MORE_2(22, k_field_left, k_field_right), AIR } },
    { 24, 358, { MORE_2(22, k_field_left, k_field_right), AIR } },
#undef AIR
    { 25, 374, { WIDE(1, 3, 1), CARDS(2, 2), WIDE(6, 2, 1), WIDE(7, 2, 1), MORE_2(13, k_mist_mesa, k_mist_mesa_right), MORE_2(14, k_mist_mesa_2, k_mist_mesa_right_2), MORE(15, k_mesa_side), WIDE(17, 2, 1) } },
