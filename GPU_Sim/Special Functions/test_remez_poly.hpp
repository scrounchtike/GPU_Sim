#ifndef TEST_REMEZ_POLY_HPP
#define TEST_REMEZ_POLY_HPP

#include "remez_poly.hpp"

namespace SFU
{

// Checks every fixed-point coefficient table (the a*fxp tables) on the small range it was fitted on.
// Prints one [PASS]/[FAIL] line per function and returns true if all passed.
// SFU::ComputeCoefficients() must have run first.
bool TestCoefficients();

}

#endif // !TEST_REMEZ_POLY_HPP
