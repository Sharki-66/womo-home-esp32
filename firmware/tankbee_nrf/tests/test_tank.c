/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 *
 * PC-Test für Füllstandsrechnung und Advertising-Format:
 *   gcc -Wall -Wextra -Werror -fsanitize=address,undefined -Isrc tests/test_tank.c \
 *       src/tank_level.c src/adv_format.c -o /tmp/test_tank && /tmp/test_tank
 */

#include <stdio.h>
#include <string.h>

#include "adv_format.h"
#include "tank_level.h"

static int s_fail;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); s_fail++; } } while (0)

static tank_caps_t caps(int32_t low, int32_t rl, int32_t high)
{
	return (tank_caps_t){ .level_low_ff = low, .rl_ff = rl, .level_high_ff = high };
}

int main(void)
{
	// Umrechnung: 2^19 = 1 pF
	CHECK(tank_raw_to_ff(1 << 19) == 1000);
	CHECK(tank_raw_to_ff(-(1 << 19)) == -1000);
	CHECK(tank_raw_to_ff(-(1 << 23)) == -16000);
	CHECK(!tank_raw_out_of_range(15 << 19));
	CHECK(tank_raw_out_of_range((1 << 23) - 1));
	CHECK(tank_raw_out_of_range(-(1 << 23)));

	// CAPDAC: für jede Kapazität und jede Startstufe zur Ruhe kommen, Ergebnis im Bereich
	CHECK(tank_capdac_to_ff(0) == 0 && tank_capdac_to_ff(31) == 96875);
	CHECK(tank_capdac_next(8, 15 << 19) == 8 && tank_capdac_next(8, -(15 << 19)) == 8);
	for (int32_t ff = 0; ff <= 111000; ff += 250) {
		for (int start = 0; start <= TANK_CAPDAC_MAX; start++) {
			uint8_t dac = (uint8_t)start;
			int steps = 0;

			for (; steps <= TANK_CAPDAC_MAX / TANK_CAPDAC_STEP + 1; steps++) {
				int64_t raw = (int64_t)(ff - tank_capdac_to_ff(dac)) * (1 << 19) / 1000;
				// Der Chip begrenzt auf ±2^23
				raw = raw > (1 << 23) - 1 ? (1 << 23) - 1 : raw < -(1 << 23) ? -(1 << 23) : raw;
				uint8_t next = tank_capdac_next(dac, (int32_t)raw);

				if (next == dac) {
					CHECK(!tank_raw_out_of_range((int32_t)raw));
					break;
				}
				dac = next;
			}
			CHECK(steps <= TANK_CAPDAC_MAX / TANK_CAPDAC_STEP + 1);
		}
	}
	// Nur Stufen im 3er-Raster, abwärts auch von der höchsten Stufe aus
	CHECK(tank_capdac_next(0, 16 << 19) == 3 && tank_capdac_next(3, -(16 << 19)) == 0);
	CHECK(tank_capdac_next(30, 16 << 19) == TANK_CAPDAC_MAX);
	CHECK(tank_capdac_next(TANK_CAPDAC_MAX, -(16 << 19)) == 30);
	// Über dem Bereich: höchste Stufe, Rohwert am Anschlag
	CHECK(tank_capdac_next(TANK_CAPDAC_MAX, (1 << 23) - 1) == TANK_CAPDAC_MAX);
	CHECK(tank_capdac_next(0, -(1 << 23)) == 0);

	tank_cal_t cal = {0};
	// Abschnitte absichtlich verschieden empfindlich: Hub unten 8000, oben 16000 fF
	tank_caps_t empty = caps(1500, 800, 700), half = caps(9500, 2800, 700);
	tank_caps_t full = caps(9500, 2800, 16700);

	// Ohne Leerabgleich weder Füllstand noch Vollabgleich
	CHECK(tank_level_permille(&cal, &empty) == TANK_LEVEL_INVALID);
	CHECK(!tank_cal_set_full(&cal, &full));
	tank_cal_set_empty(&cal, &empty);
	CHECK(!tank_cal_valid(&cal));
	CHECK(tank_level_permille(&cal, &full) == TANK_LEVEL_INVALID);

	// Unplausibler Vollabgleich lässt cal unverändert, auch wenn nur ein Abschnitt fehlt
	tank_caps_t tiny = caps(1600, 800, 800), less = caps(500, 800, 100);
	tank_caps_t only_high = caps(1500, 800, 16700);
	CHECK(!tank_cal_set_full(&cal, &tiny));
	CHECK(!tank_cal_set_full(&cal, &less));
	CHECK(!tank_cal_set_full(&cal, &half));
	CHECK(!tank_cal_set_full(&cal, &only_high));
	CHECK(cal.low_span_ff == 0 && cal.high_span_ff == 0);

	CHECK(tank_cal_set_full(&cal, &full));
	CHECK(cal.low_span_ff == 8000 && cal.high_span_ff == 16000);
	CHECK(cal.rl_empty_ff == 800 && cal.rl_full_ff == 2800);
	CHECK(tank_level_permille(&cal, &empty) == 0);
	CHECK(tank_level_permille(&cal, &half) == 500);
	CHECK(tank_level_permille(&cal, &full) == 1000);
	tank_caps_t quarter = caps(5500, 0, 700), three = caps(9500, 0, 8700);
	CHECK(tank_level_permille(&cal, &quarter) == 250);
	CHECK(tank_level_permille(&cal, &three) == 750);

	// Ein Abschnitt außerhalb verschiebt den anderen nicht
	tank_caps_t low_over = caps(12000, 0, 700), high_under = caps(5500, 0, 0);
	CHECK(tank_level_permille(&cal, &low_over) == 500);
	CHECK(tank_level_permille(&cal, &high_under) == 250);

	// Grenzen, auch mit Extremwerten ohne Überlauf
	tank_caps_t over = caps(INT32_MAX, 0, INT32_MAX), under = caps(INT32_MIN, 0, INT32_MIN);
	CHECK(tank_level_permille(&cal, &over) == 1000);
	CHECK(tank_level_permille(&cal, &under) == 0);
	tank_cal_t extreme = {0};
	tank_cal_set_empty(&extreme, &under);
	CHECK(!tank_cal_set_full(&extreme, &over));

	// Neuer Leerabgleich behält die Spannen
	tank_cal_set_empty(&cal, &tiny);
	CHECK(cal.low_span_ff == 8000 && cal.high_span_ff == 16000);
	CHECK(tank_level_permille(&cal, &tiny) == 0);

	// Messreihe 2 (docs/tankbee/kanistertest.md): Höhe ab Boden in mm, fF.
	// Der Leerwert wurde nicht gemessen. Hier mit 1,0 pF/cm von 5 auf 2 cm verlängert,
	// Oberkante = Knick bei 24,5 cm. Prüft nur die Rechnung, ist keine Kalibrierung.
	static const int32_t mr2[][3] = {
		{220, 21750, 22240}, {200, 21670, 18520}, {180, 21590, 15230}, {160, 21510, 12420},
		{140, 21420, 9900},  {130, 21300, 9110},  {120, 20530, 8890},  {100, 18740, 8710},
		{80, 16570, 8590},   {60, 14500, 8480},   {50, 13220, 8380},
	};
	tank_cal_t mc = {0};
	tank_caps_t m_empty = caps(10220, 0, 8380), m_full = caps(21810, 0, 25740);
	tank_cal_set_empty(&mc, &m_empty);
	CHECK(tank_cal_set_full(&mc, &m_full));
	for (size_t i = 0; i < sizeof(mr2) / sizeof(mr2[0]); i++) {
		tank_caps_t c = caps(mr2[i][1], 0, mr2[i][2]);
		int mm = 20 + tank_level_permille(&mc, &c) * 225 / 1000;
		int sum = 20 + (int)((int64_t)(mr2[i][1] + mr2[i][2] - 18600) * 225 / (47550 - 18600));

		printf("Messreihe 2: %3d mm -> getrennt %3d (%+d), Summe %3d (%+d)\n", mr2[i][0], mm,
		       mm - mr2[i][0], sum, sum - mr2[i][0]);
		CHECK(mm - mr2[i][0] <= 15 && mm - mr2[i][0] >= -15);
	}

	// Advertising-Format v1, Byte für Byte
	uint8_t out[TANK_ADV_LEN];
	tank_adv_t a = { .tank_type = 1, .level_permille = 500, .caps_valid = true,
			 .caps = caps(9500, -2804, 15996), .bat_mv = 3925, .seq = 7, .flags = 0x0D };
	const uint8_t soll[TANK_ADV_LEN] = { 0xFF, 0xFF, 1, 1, 0xF4, 0x01, 0xB6, 0x03, 0xE8, 0xFE,
					     0x40, 0x06, 0x55, 0x0F, 7, 0x0D };
	tank_adv_encode(&a, out);
	CHECK(memcmp(out, soll, sizeof(soll)) == 0);

	// Ungültige Werte und Begrenzung
	a.caps_valid = false;
	a.level_permille = TANK_LEVEL_INVALID;
	a.bat_mv = TANK_ADV_BAT_INVALID;
	tank_adv_encode(&a, out);
	const uint8_t inv[10] = { 0xFF, 0xFF, 0x00, 0x80, 0x00, 0x80, 0x00, 0x80, 0xFF, 0xFF };
	CHECK(memcmp(&out[4], inv, sizeof(inv)) == 0);
	a.caps_valid = true;
	a.caps = caps(INT32_MIN, INT32_MAX, 0);
	tank_adv_encode(&a, out);
	CHECK(out[6] == 0x01 && out[7] == 0x80 && out[8] == 0xFF && out[9] == 0x7F);

	printf("%s (%d Fehler)\n", s_fail ? "FEHLGESCHLAGEN" : "alle Tests ok", s_fail);
	return s_fail != 0;
}
