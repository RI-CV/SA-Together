// The bars BarLife brings to life (BarLocations.h). The doors, the rooms and their entrances are the IPLs' enex entries
// (LAe2.ipl BAR2, countrye.ipl TSDINER, countn2.ipl UFOBAR, SFSe.ipl BAR2, vegasN.ipl BAR2, SFs.ipl BAR1; gen_int5.ipl
// and int_cont.ipl inside); the rooms' spots are put by the furniture of gta_int.img (gen_int5_stream1 and 3): the
// stools, the beer taps and the drip trays of the counter, the tables (MED_DINNING_4, MED_DIN_CHAIR_1), the jukebox
// (CJ_COIN_OP) and the speakers of a dance floor (MED_SPEAKER_4).
#include "features/living-world/BarLocations.h"

#include <iterator>

namespace coop::living {

namespace {
using game::CVector;

// ----- interior 11 (BAR2): Ten Green Bottles, Misty's, the Craw Bar. Floor 997.84; the counter's front runs along
// y -76.6 from x 493 to 501 (its taps at y -77.16), the shelf of bottles behind it at y -80.25; its short side at x 492.8
// (a tap at 493.17, -78.77) with three stools at x 492.05.
const RoomSpot kRoom11Spots[] = {
    {{494.6f, -75.7f, 997.84f, 180.0f}, SpotKind::COUNTER}, {{496.3f, -75.7f, 997.84f, 180.0f}, SpotKind::COUNTER},
    {{497.9f, -75.7f, 997.84f, 180.0f}, SpotKind::COUNTER}, {{499.6f, -75.7f, 997.84f, 180.0f}, SpotKind::COUNTER},
    {{491.2f, -79.6f, 997.84f, 270.0f}, SpotKind::COUNTER},
    // the two tables by the door (506.19 and 509.95, -69.77) and the one in the corner (489.05, -75.09)
    {{506.2f, -71.0f, 997.84f, 0.0f}, SpotKind::TABLE},     {{509.9f, -71.0f, 997.84f, 0.0f}, SpotKind::TABLE},
    {{489.0f, -76.5f, 997.84f, 0.0f}, SpotKind::TABLE},
    // the tall tables along the counter (MED_DINNING_4 at y -73.21), their stools' side
    {{494.0f, -72.1f, 997.84f, 180.0f}, SpotKind::TABLE},   {{499.1f, -72.1f, 997.84f, 180.0f}, SpotKind::TABLE},
    // the two pool tables (k_pooltablesm 506.48 and 510.1, -84.84, yaw 90: their long side along y): a cue at the north
    // end, one looking on between them
    {{506.5f, -83.1f, 997.84f, 180.0f}, SpotKind::POOL},    {{510.1f, -83.1f, 997.84f, 180.0f}, SpotKind::POOL},
    {{508.3f, -83.6f, 997.84f, 120.0f}, SpotKind::WATCH},
    // the open floor between the counter's end (x 501) and the tables by the door (the corner of the jukebox and the
    // coin-ops, x 502-504 y -80 to -83, has no room to stand: measured in the game): one looking on at the pool, the
    // dancers
    {{505.0f, -80.5f, 997.84f, 180.0f}, SpotKind::WATCH},
    {{503.4f, -74.2f, 997.84f, 200.0f}, SpotKind::DANCE},   {{504.9f, -75.3f, 997.84f, 110.0f}, SpotKind::DANCE},
    {{503.3f, -76.4f, 997.84f, 330.0f}, SpotKind::DANCE},
};
const BarSpot kRoom11Bartender{497.2f, -78.9f, 997.84f, 0.0f};
const BarRoom kRoom11{11, {501.98f, -68.6f, 997.84f}, {497.0f, -77.2f, 997.84f}, kRoom11Spots, (int)std::size(kRoom11Spots),
                      false, &kRoom11Bartender, 997.84f};

// ----- interior 17 (BAR1): the club of Gaydar Station. Floor 999.69; the counter along x 501.4 from y -24 to -16 (its
// taps), the stools at x 499.85, the bottles behind at x 503.15; the tables at x 493-497 from y -19 to -9; the dance floor
// between the speakers (478-483 and 494-496, y -6 to -2) and the fence (488.38, -13.41).
const RoomSpot kRoom17Spots[] = {
    {{500.3f, -22.5f, 999.69f, 270.0f}, SpotKind::COUNTER}, {{500.3f, -20.7f, 999.69f, 270.0f}, SpotKind::COUNTER},
    {{500.3f, -18.8f, 999.69f, 270.0f}, SpotKind::COUNTER}, {{500.3f, -17.0f, 999.69f, 270.0f}, SpotKind::COUNTER},
    {{492.3f, -17.6f, 999.69f, 270.0f}, SpotKind::TABLE},   {{492.3f, -11.3f, 999.69f, 270.0f}, SpotKind::TABLE},
    // seated on the chairs (MED_DIN_CHAIR_1, z 1000.0): the rows at x 493-497 face the counter (yaw 270: east), the
    // ones at y -20.5 the dance floor (yaw 0: north)
    {{493.35f, -18.66f, 999.69f, 270.0f}, SpotKind::SEAT}, {{495.95f, -11.51f, 999.69f, 270.0f}, SpotKind::SEAT},
    {{494.33f, -16.52f, 999.69f, 270.0f}, SpotKind::SEAT}, {{484.84f, -20.5f, 999.69f, 0.0f}, SpotKind::SEAT},
    {{488.23f, -20.5f, 999.69f, 0.0f}, SpotKind::SEAT},
    // at the coin-ops (CJ_COIN_OP 503.65 and 502.41, -7.52), facing them
    {{503.0f, -8.6f, 999.69f, 0.0f}, SpotKind::WATCH},
    {{486.0f, -7.0f, 999.69f, 20.0f}, SpotKind::DANCE},     {{488.5f, -6.0f, 999.69f, 160.0f}, SpotKind::DANCE},
    {{490.5f, -7.6f, 999.69f, 250.0f}, SpotKind::DANCE},    {{487.4f, -9.2f, 999.69f, 330.0f}, SpotKind::DANCE},
};
const BarSpot kRoom17Bartender{502.4f, -20.6f, 999.69f, 90.0f};
const BarRoom kRoom17{17, {493.39f, -24.0f, 999.69f}, {501.4f, -20.2f, 999.69f}, kRoom17Spots, (int)std::size(kRoom17Spots),
                      false, &kRoom17Bartender, 999.69f};

// ----- interior 18 (UFOBAR): Lil' Probe'Inn; its counter ufo_bar at -223.12, 1405.27, measured on the spot; its pool
// table (k_pooltablesm -225.74, 1396.24, yaw 180: its long side along x) has a cue at its east end and one looking on
const RoomSpot kRoom18Spots[] = {
    {{-224.0f, 1396.24f, 26.77f, 90.0f}, SpotKind::POOL},
    {{-225.74f, 1397.7f, 26.77f, 180.0f}, SpotKind::WATCH},
};
const BarRoom kRoom18{18, {-228.2f, 1401.2f, 26.77f}, {-223.12f, 1405.27f, 26.77f}, kRoom18Spots, (int)std::size(kRoom18Spots),
                      true, nullptr, 26.77f};
// ----- interior 1 (TSDINER): the Welcome Pump; its counter trukstp at 681.45, -457.6, measured on the spot
const BarRoom kRoom1{1, {681.48f, -450.2f, -26.62f}, {681.45f, -457.6f, -26.62f}, nullptr, 0, true, nullptr, -26.62f};

// ----- the streets: measured with the world's collision (the surface under each spot, the lanes' two nearest car
// nodes); the cars on a car park, a berm or a lot (tarmac 6.5 m or more off a lane's middle, nothing under a roof),
// never on the pavement; the people 3 m or more off a lane and out of the cars' way in and out (6 m along a car, 1.6 m
// across it) and the door's
using A = Anchor;
const BarSpot kGreenParking[] = {  // the car park south of the bar and the lot west of it
    {2304.62f, -1669.63f, 13.55f, 270.0f}, {2304.62f, -1639.63f, 13.50f, 0.0f}, {2304.62f, -1632.13f, 13.50f, 0.0f},
    {2297.12f, -1669.63f, 13.81f, 0.0f},   {2297.12f, -1647.13f, 13.78f, 270.0f}, {2297.12f, -1639.63f, 13.75f, 270.0f},
};
const OutAnchor kGreenAnchors[] = {
    {{2308.12f, -1641.83f, 13.83f, 270.0f}, A::DOOR}, {{2308.12f, -1645.43f, 13.83f, 270.0f}, A::DOOR},
    {{2307.12f, -1646.43f, 13.83f, 270.0f}, A::DOOR},
    {{2319.28f, -1646.22f, 13.83f, 225.0f}, A::BACK}, {{2312.73f, -1632.04f, 13.83f, 135.0f}, A::BACK},
    {{2299.23f, -1649.63f, 13.72f, 0.0f}, A::BACK},
    {{2304.62f, -1671.73f, 13.32f, 0.0f}, A::CAR},    {{2306.72f, -1639.63f, 13.42f, 90.0f}, A::CAR},
    {{2306.72f, -1632.13f, 13.42f, 90.0f}, A::CAR},   {{2299.22f, -1669.63f, 13.74f, 90.0f}, A::CAR},
    {{2297.12f, -1649.23f, 13.78f, 0.0f}, A::CAR},    {{2297.12f, -1641.73f, 13.76f, 0.0f}, A::CAR},
    {{2304.62f, -1649.63f, 13.56f, 270.0f}, A::RADIO}, {{2302.62f, -1635.63f, 13.60f, 270.0f}, A::RADIO},
    {{2300.62f, -1637.63f, 13.66f, 270.0f}, A::RADIO},
};
const BarSpot kPumpParking[] = {  // the berm east of the diner, the lot west of it (its own front is the road's shoulder)
    {691.84f, -496.27f, 15.34f, 313.0f}, {659.35f, -495.20f, 15.34f, 358.0f},
};
const OutAnchor kPumpAnchors[] = {
    {{679.73f, -474.86f, 15.54f, 358.0f}, A::DOOR}, {{683.33f, -474.98f, 15.54f, 358.0f}, A::DOOR},
    {{678.70f, -475.83f, 15.34f, 358.0f}, A::DOOR}, {{684.30f, -476.01f, 15.34f, 358.0f}, A::DOOR},
    {{679.67f, -476.86f, 15.34f, 358.0f}, A::DOOR}, {{683.26f, -476.98f, 15.34f, 358.0f}, A::DOOR},
    {{672.57f, -473.52f, 15.54f, 178.0f}, A::WALL},
    {{689.58f, -459.56f, 15.54f, 90.0f}, A::BACK},  {{673.58f, -459.56f, 15.54f, 225.0f}, A::BACK},
    {{669.58f, -452.64f, 15.34f, 180.0f}, A::BACK},
    {{693.27f, -497.80f, 15.34f, 43.0f}, A::CAR},   {{657.25f, -495.13f, 15.34f, 268.0f}, A::CAR},
};
const BarSpot kProbeParking[] = {  // the gravel lot along the front, the berm by the road to the north
    {-81.43f, 1381.49f, 9.22f, 63.0f}, {-83.67f, 1371.43f, 9.27f, 63.0f}, {-90.38f, 1363.60f, 9.27f, 63.0f},
    {-93.73f, 1356.89f, 9.27f, 63.0f}, {-78.08f, 1388.20f, 8.72f, 190.0f}, {-65.78f, 1396.02f, 8.61f, 190.0f},
};
const OutAnchor kProbeAnchors[] = {
    {{-88.05f, 1376.08f, 9.27f, 63.0f}, A::DOOR},  {{-86.44f, 1379.30f, 9.27f, 63.0f}, A::DOOR},
    {{-85.10f, 1379.75f, 9.27f, 63.0f}, A::DOOR},  {{-86.26f, 1375.18f, 9.27f, 63.0f}, A::DOOR},
    {{-84.65f, 1378.40f, 9.27f, 63.0f}, A::DOOR},
    {{-98.59f, 1378.36f, 9.27f, 180.0f}, A::BACK},
    {{-80.50f, 1383.37f, 9.05f, 153.0f}, A::CAR},  {{-82.73f, 1373.31f, 9.27f, 153.0f}, A::CAR},
    {{-89.44f, 1365.48f, 9.27f, 153.0f}, A::CAR},  {{-92.79f, 1358.77f, 9.27f, 153.0f}, A::CAR},
    {{-80.15f, 1387.84f, 8.89f, 280.0f}, A::CAR},  {{-63.71f, 1396.39f, 8.78f, 100.0f}, A::CAR},
};
const BarSpot kMistyParking[] = {  // the berm along the kerb, parallel to it (the one before the door left out)
    {-2247.69f, -114.26f, 34.17f, 180.0f}, {-2247.69f, -106.76f, 34.17f, 0.0f}, {-2247.69f, -99.26f, 34.17f, 180.0f},
    {-2247.69f, -76.76f, 34.18f, 180.0f},
};
const OutAnchor kMistyAnchors[] = {
    {{-2244.19f, -86.46f, 34.32f, 270.0f}, A::DOOR}, {{-2244.19f, -90.06f, 34.32f, 270.0f}, A::DOOR},
    {{-2245.19f, -85.46f, 34.32f, 270.0f}, A::DOOR}, {{-2245.19f, -91.06f, 34.32f, 270.0f}, A::DOOR},
    {{-2246.19f, -86.46f, 34.32f, 270.0f}, A::DOOR}, {{-2246.19f, -90.06f, 34.32f, 270.0f}, A::DOOR},
    {{-2237.69f, -79.60f, 34.32f, 180.0f}, A::BACK}, {{-2234.20f, -79.77f, 34.32f, 135.0f}, A::BACK},
    {{-2228.55f, -102.40f, 34.32f, 0.0f}, A::BACK},
    // beside the cars on the pavement's side, never the road's
    {{-2245.59f, -114.26f, 34.31f, 90.0f}, A::CAR},  {{-2245.59f, -106.76f, 34.31f, 90.0f}, A::CAR},
    {{-2245.59f, -99.26f, 34.31f, 90.0f}, A::CAR},   {{-2245.59f, -76.76f, 34.31f, 90.0f}, A::CAR},
};
const BarSpot kQuebradosParking[] = {  // the lot across the street
    {-1468.37f, 2614.35f, 54.84f, 180.0f}, {-1455.87f, 2614.35f, 54.84f, 180.0f}, {-1448.37f, 2614.35f, 54.84f, 270.0f},
    {-1440.87f, 2614.35f, 54.79f, 270.0f}, {-1463.37f, 2619.35f, 54.84f, 180.0f},
};
const OutAnchor kQuebradosAnchors[] = {
    {{-1448.07f, 2593.35f, 54.84f, 180.0f}, A::DOOR}, {{-1451.67f, 2593.35f, 54.84f, 180.0f}, A::DOOR},
    {{-1447.07f, 2594.35f, 54.84f, 180.0f}, A::DOOR}, {{-1452.67f, 2594.35f, 54.84f, 180.0f}, A::DOOR},
    {{-1460.87f, 2592.25f, 54.84f, 0.0f}, A::WALL},
    {{-1452.98f, 2580.26f, 54.84f, 180.0f}, A::BACK}, {{-1461.18f, 2580.54f, 54.84f, 90.0f}, A::BACK},
    {{-1434.42f, 2587.71f, 54.84f, 225.0f}, A::BACK},
    {{-1470.47f, 2614.35f, 54.84f, 270.0f}, A::CAR},  {{-1453.77f, 2614.35f, 54.84f, 90.0f}, A::CAR},
    {{-1448.37f, 2616.45f, 54.84f, 180.0f}, A::CAR},  {{-1440.87f, 2616.45f, 54.82f, 180.0f}, A::CAR},
    {{-1465.47f, 2619.35f, 54.84f, 270.0f}, A::CAR},
};
const BarSpot kCrawParking[] = {  // the car park south of the bar and the berm east of the door
    {2452.15f, 2042.65f, 9.82f, 0.0f},  {2442.15f, 2042.65f, 9.82f, 0.0f}, {2459.65f, 2040.15f, 9.82f, 90.0f},
    {2467.15f, 2040.15f, 9.82f, 90.0f}, {2447.15f, 2037.65f, 9.82f, 0.0f}, {2452.15f, 2057.65f, 9.67f, 90.0f},
};
const OutAnchor kCrawAnchors[] = {
    {{2439.35f, 2063.65f, 9.82f, 0.0f}, A::DOOR},   {{2442.95f, 2063.65f, 9.82f, 0.0f}, A::DOOR},
    {{2438.35f, 2062.65f, 9.82f, 0.0f}, A::DOOR},   {{2443.95f, 2062.65f, 9.82f, 0.0f}, A::DOOR},
    {{2436.15f, 2064.75f, 9.82f, 180.0f}, A::WALL}, {{2446.15f, 2064.75f, 9.82f, 180.0f}, A::WALL},
    {{2434.15f, 2064.75f, 9.82f, 180.0f}, A::WALL}, {{2448.15f, 2064.75f, 9.82f, 180.0f}, A::WALL},
    {{2458.54f, 2069.81f, 9.82f, 180.0f}, A::BACK}, {{2423.76f, 2069.81f, 9.82f, 180.0f}, A::BACK},
    {{2454.25f, 2042.65f, 9.82f, 90.0f}, A::CAR},   {{2444.25f, 2042.65f, 9.82f, 90.0f}, A::CAR},
    {{2459.65f, 2038.05f, 9.82f, 0.0f}, A::CAR},    {{2467.15f, 2038.05f, 9.82f, 0.0f}, A::CAR},
    {{2449.25f, 2037.65f, 9.82f, 90.0f}, A::CAR},   {{2452.17f, 2059.75f, 9.82f, 180.0f}, A::CAR},
};
const BarSpot kGaydarParking[] = {  // the only room off the lanes: the berm north of the door
    {-2561.79f, 197.78f, 5.55f, 209.0f},
};
const OutAnchor kGaydarAnchors[] = {
    {{-2553.29f, 195.58f, 5.29f, 270.0f}, A::DOOR}, {{-2553.29f, 191.98f, 5.09f, 270.0f}, A::DOOR},
    {{-2554.29f, 196.58f, 5.37f, 270.0f}, A::DOOR}, {{-2554.29f, 190.98f, 5.05f, 270.0f}, A::DOOR},
    {{-2555.29f, 195.58f, 5.33f, 270.0f}, A::DOOR}, {{-2555.29f, 191.98f, 5.11f, 270.0f}, A::DOOR},
    {{-2552.19f, 188.78f, 4.90f, 90.0f}, A::WALL},  {{-2552.69f, 186.78f, 4.77f, 90.0f}, A::WALL},
    {{-2552.69f, 184.78f, 4.62f, 90.0f}, A::WALL},  {{-2552.69f, 182.78f, 4.46f, 90.0f}, A::WALL},
    {{-2556.79f, 199.78f, 5.68f, 270.0f}, A::RADIO}, {{-2558.79f, 201.78f, 5.89f, 270.0f}, A::RADIO},
    {{-2560.79f, 203.78f, 6.10f, 270.0f}, A::RADIO},
};
#define SIZED(t) t, (int)std::size(t)

// models (peds.ide, vehicles.ide); a woman's negative
// Ganton: lowriders and classics to tune; Grove's neighbours, black and Latino
const int16_t kGantonCars[] = {567, 412, 492, 536, 566, 0};  // Savanna, Voodoo, Greenwood, Blade, Tahoma
const int16_t kGantonPeople[] = {105, 106, 107, 22, 15, 48, -13, -10, -41, 0};  // FAM1-3 BMYST BMOST HMYST BFYST BFOST HFYST
// Red County and Bone County: bikes, pick-ups and muscle cars; truckers, bikers, the country's people
const int16_t kCountryCars[] = {463, 586, 543, 422, 478, 475, 542, 0};  // Freeway, Wayfarer, Sadler, Bobcat, Walton, Sabre, Clover
const int16_t kCountryPeople[] = {247, 248, 162, 159, 161, 158, 34, -157, -198, -151, 0};
// BIKERA BIKERB CWMYHB1 CWMOHB1 CWMYFR CWMOFR DWMYLC1 CWFYHB CWFYFR1 DWFYLC1
// El Quebrados: off-roaders, a dirt bike, worn sedans; the desert's cowboys, travellers and townspeople
const int16_t kDesertCars[] = {489, 500, 468, 549, 410, 0};  // Rancher, Mesa, Sanchez, Tampa, Manana
const int16_t kDesertPeople[] = {32, 33, 202, 128, 132, 247, -131, -31, -201, 0};
// DWMOLC1 DWMOLC2 DWMYLC2 DNMYLC DNMOLC1 BIKERA DNFYLC DWFOLC DWFYLC2
// San Francisco: compacts, coupés and sports cars
const int16_t kSfCars[] = {496, 589, 587, 602, 533, 0};  // Blista Compact, Club, Euros, Alpha, Feltzer
// Garcia (Misty's): the docks' and the night's workers
const int16_t kMistyPeople[] = {188, 142, 101, 153, 236, -233, -226, -93, 0};  // SWMYST SBMYST WMYST WMYCONB SWMOST SWFYST SOFYST WFYST
// Queens (Gaydar Station): a club's crowd
const int16_t kClubPeople[] = {217, 72, 73, 170, 188, -211, -216, -169, -93, 0};  // WMYCLOT SWMYHP1/2 SOMYST SWMYST WFYCLOT SWFYRI SOFYRI WFYST
// Las Venturas: sports cars, convertibles and bikes; tourists, gamblers, bikers of the road, the night's people
const int16_t kLvCars[] = {480, 439, 477, 521, 506, 0};  // Comet, Stallion, ZR-350, FCR-900, Super GT
const int16_t kLvPeople[] = {212, 213, 82, 83, 247, 248, -87, -244, -246, 0};
// VWMOTR1 VWMOTR2 VHMYELV VBMYELV BIKERA BIKERB VWFYST1 VBFYST2 VHFYST3

const Bar kBars[] = {
    {"Ten Green Bottles", {2309.62f, -1643.63f, 13.84f}, {2308.12f, -1643.63f, 13.84f}, &kRoom11, kGantonCars, kGantonPeople, 176,
     Biome::HOOD, true, true, SIZED(kGreenParking), SIZED(kGreenAnchors), Reprisal::RETAKE},
    {"The Welcome Pump", {681.58f, -473.42f, 15.59f}, {681.49f, -476.16f, 15.59f}, &kRoom1, kCountryCars, kCountryPeople, 177,
     Biome::RURAL, false, false, SIZED(kPumpParking), SIZED(kPumpAnchors), Reprisal::COUNTRY},
    {"Lil' Probe'Inn", {-88.59f, 1378.36f, 9.57f}, {-86.59f, 1377.36f, 9.57f}, &kRoom18, kCountryCars, kCountryPeople, 177,
     Biome::RURAL, false, false, SIZED(kProbeParking), SIZED(kProbeAnchors), Reprisal::COUNTRY},
    {"Misty's", {-2242.69f, -88.26f, 34.36f}, {-2245.38f, -88.26f, 34.36f}, &kRoom11, kSfCars, kMistyPeople, 177,
     Biome::NIGHT, false, false, SIZED(kMistyParking), SIZED(kMistyAnchors), Reprisal::CITY},
    // the game has no bar there: the street of El Quebrados in front of its barber's (countryN.ipl BARBER2)
    {"El Quebrados", {-1449.87f, 2591.85f, 54.84f}, {-1449.87f, 2593.85f, 54.84f}, nullptr, kDesertCars, kDesertPeople, 0,
     Biome::RURAL, false, false, SIZED(kQuebradosParking), SIZED(kQuebradosAnchors), Reprisal::COUNTRY},
    {"The Craw Bar", {2441.15f, 2065.15f, 9.85f}, {2441.15f, 2062.04f, 9.85f}, &kRoom11, kLvCars, kLvPeople, -214,
     Biome::NIGHT, true, false, SIZED(kCrawParking), SIZED(kCrawAnchors), Reprisal::CITY},
    {"Gaydar Station", {-2551.79f, 193.78f, 5.22f}, {-2553.79f, 193.78f, 5.22f}, &kRoom17, kSfCars, kClubPeople, 176,
     Biome::NIGHT, true, true, SIZED(kGaydarParking), SIZED(kGaydarAnchors), Reprisal::TOYS},
};
#undef SIZED
}  // namespace

const Bar* Bars() { return kBars; }
int BarCount() { return (int)std::size(kBars); }

}  // namespace coop::living
