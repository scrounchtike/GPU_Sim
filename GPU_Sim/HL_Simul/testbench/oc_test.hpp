
#ifndef OC_TEST_HPP
#define OC_TEST_HPP

namespace Testbench
{

// Operand collectors, OC controller and register file: operand values and number of cycles,
// with and without bank conflicts. Prints [PASS]/[FAIL] lines, returns true if all passed.
bool TestOC();

}

#endif // !OC_TEST_HPP
