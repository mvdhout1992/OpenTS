/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Tests where a blast that is centered on its cell measures damage from.
//
// Needs no game data.

#include "always.h"

#include "blastcenter.h"

#include "doctest/doctest.h"

namespace {

Cell const CELL(10, 20);

// The impact at the offset within CELL, at the height.
Coord Impact(int x, int y, int z)
{
	return(Coord(CELL.X * CELL_LEPTON_W + x, CELL.Y * CELL_LEPTON_H + y, z));
}

}


TEST_CASE("impacts across a level cell share its center")
{
	Coord const center(CELL, 104);

	CHECK(Blast_Cell_Center(Impact(0, 0, 104), 104, 104) == center);
	CHECK(Blast_Cell_Center(Impact(CELL_LEPTON_W - 1, CELL_LEPTON_H - 1, 104), 104, 104) == center);
	CHECK(Blast_Cell_Center(center, 104, 104) == center);
}


TEST_CASE("impacts on the ground of a slope cell share the ground at its center")
{
	Coord const center(CELL, 52);

	CHECK(Blast_Cell_Center(Impact(0, 0, 0), 0, 52) == center);
	CHECK(Blast_Cell_Center(Impact(CELL_LEPTON_W - 1, 0, 103), 103, 52) == center);
}


TEST_CASE("a centered blast keeps its height above the ground")
{
	CHECK(Blast_Cell_Center(Impact(30, 40, 416), 0, 0).Z == 416);
	CHECK(Blast_Cell_Center(Impact(0, 0, 416), 0, 52).Z == 468);
}


TEST_CASE("impacts in neighboring cells keep separate centers")
{
	Coord const last = Blast_Cell_Center(Impact(CELL_LEPTON_W - 1, 0, 0), 0, 0);
	Coord const first = Blast_Cell_Center(Impact(CELL_LEPTON_W, 0, 0), 0, 0);

	CHECK(first.X - last.X == CELL_LEPTON_W);
}
